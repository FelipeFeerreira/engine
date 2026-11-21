// Backend OpenGL 4.6 core (ADR-001). É o único arquivo do projeto que pode falar GL.
//
// Chamada por frame: begin_frame -> set_camera -> clear -> draw_sprite xN -> end_frame.
// end_frame sobe os vértices de uma vez e emite **uma** chamada de desenho por faixa
// do batch (10 mil sprites com o mesmo atlas = 1 glDrawElements).
#define GL_GLEXT_PROTOTYPES 1

#include "render/IRenderer.h"

#if defined(ENGINE_HAVE_GL)

#include <GL/glcorearb.h>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/log.h"
#include "render/atlas.h"
#include "render/mesh.h"
#include "render/sprite_batch.h"

namespace eng {
namespace {

const char* kVertexSrc = R"GLSL(
#version 460 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
uniform mat4 uViewProj;
out vec2 vUV;
out vec4 vColor;
void main() {
    vUV = aUV;
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 0.0, 1.0);
}
)GLSL";

const char* kFragmentSrc = R"GLSL(
#version 460 core
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTex;
out vec4 oColor;
void main() {
    oColor = texture(uTex, vUV) * vColor;
}
)GLSL";

const char* kVertex3DSrc = R"GLSL(
#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
uniform mat4 uModel;
uniform mat4 uViewProj;
out vec3 vNormal;
out vec3 vMundo;
void main() {
    vNormal = mat3(uModel) * aNormal;   // normal em espaço de mundo (escala uniforme)
    vMundo = (uModel * vec4(aPos, 1.0)).xyz;
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
)GLSL";

const char* kShadowVertexSrc = R"GLSL(
#version 460 core
layout(location = 0) in vec3 aPos;
uniform mat4 uModel;
uniform mat4 uLightVP;
void main() { gl_Position = uLightVP * uModel * vec4(aPos, 1.0); }
)GLSL";

const char* kShadowFragmentSrc = R"GLSL(
#version 460 core
// Passada de profundidade: o FBO de sombra não tem anexo de cor, nada a escrever.
void main() {}
)GLSL";

const char* kFragment3DSrc = R"GLSL(
#version 460 core
in vec3 vNormal;
in vec3 vMundo;
uniform vec3 uCor;
uniform vec3 uLuzDir;      // direção em que a luz viaja
uniform float uAmbiente;   // 0..1
uniform mat4 uLightVP;     // mundo -> espaço da luz (shadow map)
uniform sampler2D uShadowMap;
uniform int uTemSombra;    // 0 = sem consulta (A/B do teste)
uniform float uBias;
out vec4 oCor;

// PCF 3x3: média de 9 comparações de profundidade.
float fator_sombra() {
    if (uTemSombra == 0) return 1.0;
    vec4 p = uLightVP * vec4(vMundo, 1.0);
    vec3 c = p.xyz / p.w * 0.5 + 0.5;
    if (c.x <= 0.0 || c.x >= 1.0 || c.y <= 0.0 || c.y >= 1.0 || c.z >= 1.0) return 1.0;
    float atual = c.z - uBias;
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float soma = 0.0;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            float d = texture(uShadowMap, c.xy + vec2(dx, dy) * texel).r;
            soma += (atual <= d) ? 1.0 : 0.0;
        }
    }
    return soma / 9.0;
}

void main() {
    vec3 n = normalize(vNormal);
    float ndl = max(dot(n, -normalize(uLuzDir)), 0.0);   // luz direcional difusa
    float sombra = fator_sombra();
    float luz = uAmbiente + (1.0 - uAmbiente) * ndl * sombra;
    oCor = vec4(uCor * luz, 1.0);
}
)GLSL";

GLuint compilar(GLenum tipo, const char* src) {
    const GLuint sh = glCreateShader(tipo);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(sh, sizeof log, nullptr, log);
        ENG_ERROR("render", "shader %u nao compilou: %s", tipo, log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

class GlRenderer final : public IRenderer {
public:
    bool init(int width, int height) override {
        width_ = width;
        height_ = height;
        const auto* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if (!ver) {
            ENG_ERROR("render", "sem contexto GL corrente; backend GL nao pode iniciar");
            return false;
        }
        ENG_INFO("render", "backend GL em %s", ver);

        const GLuint vs = compilar(GL_VERTEX_SHADER, kVertexSrc);
        const GLuint fs = compilar(GL_FRAGMENT_SHADER, kFragmentSrc);
        if (!vs || !fs) return false;
        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);
        GLint ok = 0;
        glGetProgramiv(program_, GL_LINK_STATUS, &ok);
        glDeleteShader(vs);
        glDeleteShader(fs);
        if (!ok) {
            char log[1024] = {};
            glGetProgramInfoLog(program_, sizeof log, nullptr, log);
            ENG_ERROR("render", "programa nao linkou: %s", log);
            return false;
        }
        u_view_proj_ = glGetUniformLocation(program_, "uViewProj");
        u_tex_ = glGetUniformLocation(program_, "uTex");

        // Atlas padrão: 4x4 tiles de 32x32 gerados em memória.
        atlas_ = make_demo_atlas();
        glCreateTextures(GL_TEXTURE_2D, 1, &atlas_tex_);
        glTextureStorage2D(atlas_tex_, 1, GL_RGBA8, atlas_.width, atlas_.height);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(atlas_tex_, 0, 0, 0, atlas_.width, atlas_.height, GL_RGBA,
                            GL_UNSIGNED_BYTE, atlas_.rgba.data());
        glTextureParameteri(atlas_tex_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(atlas_tex_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(atlas_tex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(atlas_tex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // Vértices e índices crescem conforme a cena: a capacidade fixa cortava
        // silenciosamente qualquer cena acima de 16.384 quads (achado do Revisor).
        ensure_capacity(max_quads_);

        glCreateVertexArrays(1, &vao_);
        glVertexArrayVertexBuffer(vao_, 0, vbo_, 0, sizeof(SpriteVertex));
        glVertexArrayElementBuffer(vao_, ebo_);
        glEnableVertexArrayAttrib(vao_, 0);
        glVertexArrayAttribFormat(vao_, 0, 2, GL_FLOAT, GL_FALSE, offsetof(SpriteVertex, x));
        glVertexArrayAttribBinding(vao_, 0, 0);
        glEnableVertexArrayAttrib(vao_, 1);
        glVertexArrayAttribFormat(vao_, 1, 2, GL_FLOAT, GL_FALSE, offsetof(SpriteVertex, u));
        glVertexArrayAttribBinding(vao_, 1, 0);
        glEnableVertexArrayAttrib(vao_, 2);
        glVertexArrayAttribFormat(vao_, 2, 4, GL_FLOAT, GL_FALSE, offsetof(SpriteVertex, r));
        glVertexArrayAttribBinding(vao_, 2, 0);

        // Programa 3D (forward mínimo): posição + normal, luz direcional, sem sombra.
        {
            const GLuint vs3 = compilar(GL_VERTEX_SHADER, kVertex3DSrc);
            const GLuint fs3 = compilar(GL_FRAGMENT_SHADER, kFragment3DSrc);
            if (!vs3 || !fs3) return false;
            program3d_ = glCreateProgram();
            glAttachShader(program3d_, vs3);
            glAttachShader(program3d_, fs3);
            glLinkProgram(program3d_);
            GLint ok3 = 0;
            glGetProgramiv(program3d_, GL_LINK_STATUS, &ok3);
            glDeleteShader(vs3);
            glDeleteShader(fs3);
            if (!ok3) {
                char log[1024] = {};
                glGetProgramInfoLog(program3d_, sizeof log, nullptr, log);
                ENG_ERROR("render", "programa 3D nao linkou: %s", log);
                return false;
            }
            u3_model_ = glGetUniformLocation(program3d_, "uModel");
            u3_viewproj_ = glGetUniformLocation(program3d_, "uViewProj");
            u3_cor_ = glGetUniformLocation(program3d_, "uCor");
            u3_luz_ = glGetUniformLocation(program3d_, "uLuzDir");
            u3_amb_ = glGetUniformLocation(program3d_, "uAmbiente");
            u3_lightvp_ = glGetUniformLocation(program3d_, "uLightVP");
            u3_sombra_ = glGetUniformLocation(program3d_, "uShadowMap");
            u3_temsombra_ = glGetUniformLocation(program3d_, "uTemSombra");
            u3_bias_ = glGetUniformLocation(program3d_, "uBias");
        }

        // Programa de profundidade da luz (só posição) e o FBO de sombra 1024x1024.
        {
            const GLuint vs = compilar(GL_VERTEX_SHADER, kShadowVertexSrc);
            const GLuint fs = compilar(GL_FRAGMENT_SHADER, kShadowFragmentSrc);
            if (!vs || !fs) return false;
            program_shadow_ = glCreateProgram();
            glAttachShader(program_shadow_, vs);
            glAttachShader(program_shadow_, fs);
            glLinkProgram(program_shadow_);
            GLint ok = 0;
            glGetProgramiv(program_shadow_, GL_LINK_STATUS, &ok);
            glDeleteShader(vs);
            glDeleteShader(fs);
            if (!ok) {
                ENG_ERROR("render", "programa de profundidade nao linkou");
                return false;
            }
            us_model_ = glGetUniformLocation(program_shadow_, "uModel");
            us_lightvp_ = glGetUniformLocation(program_shadow_, "uLightVP");

            glCreateTextures(GL_TEXTURE_2D, 1, &shadow_tex_);
            glTextureStorage2D(shadow_tex_, 1, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize);
            glTextureParameteri(shadow_tex_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTextureParameteri(shadow_tex_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTextureParameteri(shadow_tex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(shadow_tex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glCreateFramebuffers(1, &shadow_fbo_);
            glNamedFramebufferTexture(shadow_fbo_, GL_DEPTH_ATTACHMENT, shadow_tex_, 0);
            glNamedFramebufferDrawBuffer(shadow_fbo_, GL_NONE);
            glNamedFramebufferReadBuffer(shadow_fbo_, GL_NONE);
            const GLenum st = glCheckNamedFramebufferStatus(shadow_fbo_, GL_FRAMEBUFFER);
            if (st != GL_FRAMEBUFFER_COMPLETE) {
                ENG_ERROR("render", "FBO de sombra incompleto (0x%x)", st);
                return false;
            }
            ENG_INFO("render", "shadow map %dx%d (uma luz direcional, PCF 3x3)", kShadowSize,
                     kShadowSize);
        }

        glGenQueries(1, &primitives_query_);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        return true;
    }

    void shutdown() override {
        if (primitives_query_) glDeleteQueries(1, &primitives_query_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        if (ebo_) glDeleteBuffers(1, &ebo_);
        if (vbo_) glDeleteBuffers(1, &vbo_);
        if (target_fbo_) glDeleteFramebuffers(1, &target_fbo_);
        if (target_tex_) glDeleteTextures(1, &target_tex_);
        target_fbo_ = target_tex_ = 0;
        for (auto& kv : textures_) {
            if (kv.second) glDeleteTextures(1, &kv.second);
        }
        textures_.clear();
        if (atlas_tex_) glDeleteTextures(1, &atlas_tex_);
        for (auto& kv : meshes_) {
            if (kv.second.vao) glDeleteVertexArrays(1, &kv.second.vao);
            if (kv.second.vbo) glDeleteBuffers(1, &kv.second.vbo);
            if (kv.second.ebo) glDeleteBuffers(1, &kv.second.ebo);
        }
        meshes_.clear();
        if (shadow_fbo_) glDeleteFramebuffers(1, &shadow_fbo_);
        if (shadow_tex_) glDeleteTextures(1, &shadow_tex_);
        shadow_fbo_ = shadow_tex_ = 0;
        if (program_shadow_) glDeleteProgram(program_shadow_);
        program_shadow_ = 0;
        if (depth_rb_) glDeleteRenderbuffers(1, &depth_rb_);
        depth_rb_ = 0;
        if (program3d_) glDeleteProgram(program3d_);
        program3d_ = 0;
        if (program_) glDeleteProgram(program_);
        primitives_query_ = vao_ = ebo_ = vbo_ = atlas_tex_ = program_ = 0;
    }

    void begin_frame() override {
        batch_.begin();
        stats_ = DrawStats{};
        if (query_pending_) {
            GLuint v = 0;
            glGetQueryObjectuiv(primitives_query_, GL_QUERY_RESULT, &v);
            driver_primitives_ = v;
            query_pending_ = false;
        }
        // Uma query por frame (e não por faixa): sem isso o modo --naive, que desenha
        // sprite a sprite, reporta só as primitivas do último desenho.
        glBeginQuery(GL_PRIMITIVES_SUBMITTED, primitives_query_);
        query_open_ = true;
    }

    void set_camera(const Camera2D& cam) override { camera_ = cam; }

    void clear(Color c) override {
        glClearColor(c.r, c.g, c.b, c.a);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    void draw_sprite(const Sprite& s) override {
        if (batch_enabled_) {
            batch_.submit(s);
            return;
        }
        // Modo ingênuo (para o A/B): 1 sprite = 1 chamada de desenho, sem batch.
        batch_.begin();
        batch_.submit(s);
        batch_.end();
        emit_draws();
        DrawStats st = batch_.stats();
        stats_.sprites += st.sprites;
        stats_.vertices += st.vertices;
        stats_.indices += st.indices;
    }

    void end_frame() override {
        if (batch_enabled_) {
            batch_.end();
            emit_draws();
            const DrawStats so_2d = batch_.stats();
            stats_ = so_2d;
            stats_.draw_calls += mesh_draws_frame_ + shadow_draws_frame_;
            mesh_draws_frame_ = 0;
            shadow_draws_frame_ = 0;
        } else {
            stats_.draw_calls = draw_calls_frame_ + mesh_draws_frame_ + shadow_draws_frame_;
            stats_.texture_switches = 0;
            mesh_draws_frame_ = 0;
            shadow_draws_frame_ = 0;
        }
        draw_calls_frame_ = 0;
        if (query_open_) {
            glEndQuery(GL_PRIMITIVES_SUBMITTED);
            query_open_ = false;
            query_pending_ = true;
        }
    }

    const DrawStats& stats() const override { return stats_; }
    const char* name() const override { return "gl46"; }

    // Alvo offscreen: o jogo tem resolução própria e o painel recebe um blit com
    // letterbox (proporção preservada, sem esticar quando a janela muda).
    bool begin_target(int w, int h) override {
        if (w <= 0 || h <= 0) return false;
        if (!target_fbo_ || w != target_w_ || h != target_h_) {
            if (target_fbo_) glDeleteFramebuffers(1, &target_fbo_);
            if (target_tex_) glDeleteTextures(1, &target_tex_);
            target_fbo_ = target_tex_ = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &target_tex_);
            glTextureStorage2D(target_tex_, 1, GL_RGBA8, w, h);
            glTextureParameteri(target_tex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(target_tex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glCreateFramebuffers(1, &target_fbo_);
            glNamedFramebufferTexture(target_fbo_, GL_COLOR_ATTACHMENT0, target_tex_, 0);
            // Profundidade: sem ela o teste de depth da passada 3D não existe.
            if (depth_rb_) glDeleteRenderbuffers(1, &depth_rb_);
            glCreateRenderbuffers(1, &depth_rb_);
            glNamedRenderbufferStorage(depth_rb_, GL_DEPTH_COMPONENT24, w, h);
            glNamedFramebufferRenderbuffer(target_fbo_, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                           depth_rb_);
            const GLenum ok = glCheckNamedFramebufferStatus(target_fbo_, GL_FRAMEBUFFER);
            if (ok != GL_FRAMEBUFFER_COMPLETE) {
                ENG_ERROR("render", "FBO incompleto (0x%x) com %dx%d", ok, w, h);
                glDeleteFramebuffers(1, &target_fbo_);
                glDeleteTextures(1, &target_tex_);
                target_fbo_ = target_tex_ = 0;
                return false;
            }
            target_w_ = w;
            target_h_ = h;
            ENG_INFO("render", "alvo offscreen: %dx%d", w, h);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
        glViewport(0, 0, w, h);
        target_active_ = true;
        return true;
    }

    void end_target() override {
        if (!target_active_) return;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        target_active_ = false;
    }

    bool blit_target(int x, int y, int w, int h) override {
        if (!target_fbo_ || w <= 0 || h <= 0) return false;
        // Letterbox: cabe o alvo dentro do painel mantendo a proporção; o resto fica preto.
        const float escala = std::fmin(static_cast<float>(w) / static_cast<float>(target_w_),
                                       static_cast<float>(h) / static_cast<float>(target_h_));
        const int dw = static_cast<int>(std::lround(target_w_ * escala));
        const int dh = static_cast<int>(std::lround(target_h_ * escala));
        const int dx = x + (w - dw) / 2;
        const int dy = y + (h - dh) / 2;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, target_fbo_);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, target_w_, target_h_, dx, dy, dx + dw, dy + dh,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        blit_x_ = dx;
        blit_y_ = dy;
        blit_w_ = dw;
        blit_h_ = dh;
        blit_aspect_ = dh > 0 ? static_cast<float>(dw) / static_cast<float>(dh) : 0.0f;
        return true;
    }

    bool blit_rect(int& x, int& y, int& w, int& h) const override {
        if (blit_w_ <= 0) return false;
        x = blit_x_;
        y = blit_y_;
        w = blit_w_;
        h = blit_h_;
        return true;
    }

    float blit_aspect() const override { return blit_aspect_; }

    void target_size(int& w, int& h) const override {
        w = target_w_;
        h = target_h_;
    }

    std::uint32_t create_mesh(const MeshData& mesh) override {
        if (!mesh.valido()) {
            ENG_ERROR("render", "mesh invalido (vertices=%zu indices=%zu)", mesh.vertices.size(),
                      mesh.indices.size());
            return 0;
        }
        MeshGpu g;
        g.index_count = static_cast<GLsizei>(mesh.indices.size());
        glCreateBuffers(1, &g.vbo);
        glNamedBufferStorage(g.vbo,
                             static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(float)),
                             mesh.vertices.data(), 0);  // estático
        glCreateBuffers(1, &g.ebo);
        glNamedBufferStorage(g.ebo,
                             static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                             mesh.indices.data(), 0);
        glCreateVertexArrays(1, &g.vao);
        glVertexArrayVertexBuffer(g.vao, 0, g.vbo, 0, kMeshStrideBytes);
        glVertexArrayElementBuffer(g.vao, g.ebo);
        glEnableVertexArrayAttrib(g.vao, 0);
        glVertexArrayAttribFormat(g.vao, 0, 3, GL_FLOAT, GL_FALSE, 0);
        glVertexArrayAttribBinding(g.vao, 0, 0);
        glEnableVertexArrayAttrib(g.vao, 1);
        glVertexArrayAttribFormat(g.vao, 1, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float));
        glVertexArrayAttribBinding(g.vao, 1, 0);
        const std::uint32_t id = next_mesh_++;
        meshes_[id] = g;
        ENG_INFO("render", "mesh %u: %zu vertices, %zu indices", id, mesh.vertex_count(),
                 mesh.indices.size());
        return id;
    }

    bool begin_3d(const Camera3D& cam) override {
        if (!program3d_) return false;
        cam3d_ = cam;
        glUseProgram(program3d_);
        const Mat4 vp = cam.view_proj();
        glUniformMatrix4fv(u3_viewproj_, 1, GL_FALSE, &vp[0][0]);
        glUniform3f(u3_luz_, -0.5f, -1.0f, -0.35f);  // luz de cima e de frente
        glUniform1f(u3_amb_, 0.22f);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);  // a cor já foi limpa pelo clear()
        return true;
    }

    void draw_mesh(std::uint32_t mesh_id, const Mat4& model, const Color& cor) override {
        if (meshes_.find(mesh_id) == meshes_.end()) return;
        // Guarda para desenhar duas vezes (profundidade da luz e cor). Conta a chamada
        // da passada de cor; a da sombra é contada junto no fim.
        frame_meshes_.push_back(MeshDraw{mesh_id, model, cor});
        ++mesh_draws_frame_;
        ++stats_.draw_calls;
    }

    void set_shadow_enabled(bool on) override {
        shadow_enabled_ = on;
        ENG_INFO("render", "sombra %s", on ? "ligada" : "desligada");
    }

    void end_3d() override {
        desenhar_sombra();
        desenhar_cor();

        frame_meshes_.clear();
        glDisable(GL_DEPTH_TEST);
        glBindVertexArray(0);
    }

    bool read_pixel(int x, int y, std::uint8_t rgba[4]) override {
        if (program_ == 0 || !rgba) return false;  // renderer sem init não tem o que ler
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return true;
    }

    bool read_region(int x, int y, int w, int h, std::uint8_t* rgba) override {
        if (!rgba || w <= 0 || h <= 0) return false;
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        return true;
    }

    std::uint32_t driver_primitives() const override { return driver_primitives_; }

    // Sobe uma imagem RGBA8 e devolve o id que os sprites usam em `texture`.
    TextureId create_texture(int w, int h, const std::uint8_t* rgba) override {
        if (!rgba || w <= 0 || h <= 0) return kTextureDefault;
        GLuint tex = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &tex);
        glTextureStorage2D(tex, 1, GL_RGBA8, w, h);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(tex, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        const TextureId id = next_texture_++;
        textures_[id] = tex;
        ENG_INFO("render", "textura %u: %dx%d (%zu no total)", id, w, h, textures_.size());
        return id;
    }

    void set_batch_enabled(bool on) override {
        batch_enabled_ = on;
        ENG_INFO("render", "batch %s", on ? "ligado" : "desligado (1 chamada por sprite)");
    }

private:
    // Cresce o par VBO/EBO em potência de dois até caber `quads` da cena.
    void ensure_capacity(std::size_t quads) {
        if (quads <= capacity_quads_ && vbo_ != 0 && ebo_ != 0) return;
        std::size_t cap = capacity_quads_ > 0 ? capacity_quads_ : 1024;
        while (cap < quads) cap *= 2;
        vbo_bytes_ = static_cast<GLsizeiptr>(cap * kQuadVertices * sizeof(SpriteVertex));
        std::vector<std::uint32_t> idx(cap * kQuadIndices);
        SpriteBatch::fill_quad_indices(idx.data(), cap);
        if (vbo_ == 0) glCreateBuffers(1, &vbo_);
        if (ebo_ == 0) glCreateBuffers(1, &ebo_);
        glNamedBufferData(vbo_, vbo_bytes_, nullptr, GL_DYNAMIC_DRAW);
        glNamedBufferData(ebo_, static_cast<GLsizeiptr>(idx.size() * sizeof(std::uint32_t)),
                          idx.data(), GL_STATIC_DRAW);
        capacity_quads_ = cap;
        ENG_INFO("render", "buffers: %zu quads (%.1f MB de vértices)", capacity_quads_,
                 static_cast<double>(vbo_bytes_) / (1024.0 * 1024.0));
    }

    void emit_draws() {
        const auto& verts = batch_.vertices();
        const auto& ranges = batch_.ranges();
        if (ranges.empty()) return;
        const std::size_t quads = verts.size() / kQuadVertices;
        ensure_capacity(quads);
        // Orfandade antes do upload: evita o driver esperar o frame anterior terminar
        // de ler o VBO (o "sync implícito" que o Revisor apontou).
        glNamedBufferData(vbo_, static_cast<GLsizeiptr>(vbo_bytes_), nullptr, GL_DYNAMIC_DRAW);
        glNamedBufferSubData(vbo_, 0,
                             static_cast<GLsizeiptr>(verts.size() * sizeof(SpriteVertex)),
                             verts.data());
        glUseProgram(program_);
        glUniformMatrix4fv(u_view_proj_, 1, GL_FALSE, &camera_.view_proj()[0][0]);
        glUniform1i(u_tex_, 0);
        glBindVertexArray(vao_);
        for (const auto& r : ranges) {
            // Troca de textura = troca de faixa (o batch já quebrou por isso).
            glBindTextureUnit(0, gl_texture_for(r.texture));
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(r.index_count), GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>(r.index_offset * sizeof(std::uint32_t)));
            ++draw_calls_frame_;
        }
    }

    GLuint gl_texture_for(TextureId id) const {
        if (id == kTextureDefault) return atlas_tex_;
        const auto it = textures_.find(id);
        return it != textures_.end() ? it->second : atlas_tex_;
    }

private:
    struct MeshDraw {
        std::uint32_t mesh = 0;
        Mat4 model{1.0f};
        Color cor{};
    };

    void desenhar_sombra() {
        if (!shadow_enabled_ || frame_meshes_.empty() || !shadow_fbo_ || !program_shadow_) return;
        // Matriz da luz: olha para a origem vindo do lado oposto ao da direção da luz.
        const Vec3 dir = glm::normalize(Vec3(-0.55f, -1.0f, -0.35f));
        const Vec3 olho = -dir * 18.0f;
        const Mat4 v = glm::lookAt(olho, Vec3(0.0f), Vec3(0.0f, 1.0f, 0.0f));
        const Mat4 pr = glm::ortho(-8.0f, 8.0f, -8.0f, 8.0f, 0.1f, 40.0f);
        light_vp_ = pr * v;

        glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo_);
        glViewport(0, 0, kShadowSize, kShadowSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        // Offset evita "acne" (a própria superfície se sombreando).
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.0f, 4.0f);
        glUseProgram(program_shadow_);
        glUniformMatrix4fv(us_lightvp_, 1, GL_FALSE, &light_vp_[0][0]);
        for (const MeshDraw& d : frame_meshes_) {
            const auto it = meshes_.find(d.mesh);
            if (it == meshes_.end()) continue;
            glUniformMatrix4fv(us_model_, 1, GL_FALSE, &d.model[0][0]);
            glBindVertexArray(it->second.vao);
            glDrawElements(GL_TRIANGLES, it->second.index_count, GL_UNSIGNED_INT, nullptr);
            ++shadow_draws_frame_;
        }
        glDisable(GL_POLYGON_OFFSET_FILL);

        // Volta para o alvo de cor (FBO do editor) com o viewport dele.
        glBindFramebuffer(GL_FRAMEBUFFER, target_active_ ? target_fbo_ : 0);
        glViewport(0, 0, target_w_ > 0 ? target_w_ : 1280, target_h_ > 0 ? target_h_ : 720);
    }

    void desenhar_cor() {
        if (frame_meshes_.empty() || !program3d_) return;
        glUseProgram(program3d_);
        const Mat4 vp = cam3d_.view_proj();
        glUniformMatrix4fv(u3_viewproj_, 1, GL_FALSE, &vp[0][0]);
        glUniformMatrix4fv(u3_lightvp_, 1, GL_FALSE, &light_vp_[0][0]);
        glUniform3f(u3_luz_, -0.55f, -1.0f, -0.35f);
        glUniform1f(u3_amb_, 0.22f);
        glUniform1i(u3_temsombra_, shadow_enabled_ ? 1 : 0);
        glUniform1f(u3_bias_, 0.0025f);
        glBindTextureUnit(1, shadow_tex_);
        glUniform1i(u3_sombra_, 1);
        for (const MeshDraw& d : frame_meshes_) {
            const auto it = meshes_.find(d.mesh);
            if (it == meshes_.end()) continue;
            glUniformMatrix4fv(u3_model_, 1, GL_FALSE, &d.model[0][0]);
            glUniform3f(u3_cor_, d.cor.r, d.cor.g, d.cor.b);
            glBindVertexArray(it->second.vao);
            glDrawElements(GL_TRIANGLES, it->second.index_count, GL_UNSIGNED_INT, nullptr);
        }
    }

    static constexpr std::size_t max_quads_ = 16384;
    static constexpr int kShadowSize = 1024;  // faixa inicial; cresce sob demanda
    std::size_t capacity_quads_ = 0;
    GLsizeiptr vbo_bytes_ = 0;

    SpriteBatch batch_{max_quads_};
    Camera2D camera_;
    DrawStats stats_{};
    AtlasImage atlas_{};
    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    GLuint atlas_tex_ = 0;
    GLuint primitives_query_ = 0;
    GLuint program3d_ = 0;
    GLint u3_model_ = -1;
    GLint u3_viewproj_ = -1;
    GLint u3_cor_ = -1;
    GLint u3_luz_ = -1;
    GLint u3_amb_ = -1;
    GLint u3_lightvp_ = -1;
    GLint u3_sombra_ = -1;
    GLint u3_temsombra_ = -1;
    GLint u3_bias_ = -1;
    GLuint depth_rb_ = 0;
    GLuint program_shadow_ = 0;
    GLint us_model_ = -1;
    GLint us_lightvp_ = -1;
    GLuint shadow_tex_ = 0;
    GLuint shadow_fbo_ = 0;
    Mat4 light_vp_{1.0f};
    bool shadow_enabled_ = true;
    int shadow_draws_frame_ = 0;
    std::vector<MeshDraw> frame_meshes_;
    int mesh_draws_frame_ = 0;
    std::uint32_t next_mesh_ = 1;
    Camera3D cam3d_;
    struct MeshGpu {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLuint ebo = 0;
        GLsizei index_count = 0;
    };
    std::unordered_map<std::uint32_t, MeshGpu> meshes_;
    std::unordered_map<TextureId, GLuint> textures_;
    GLuint target_fbo_ = 0;
    GLuint target_tex_ = 0;
    int target_w_ = 0;
    int target_h_ = 0;
    int blit_x_ = 0;
    int blit_y_ = 0;
    int blit_w_ = 0;
    int blit_h_ = 0;
    float blit_aspect_ = 0.0f;
    bool target_active_ = false;
    TextureId next_texture_ = 1;
    GLint u_view_proj_ = -1;
    GLint u_tex_ = -1;
    int width_ = 0;
    int height_ = 0;
    int draw_calls_frame_ = 0;
    bool batch_enabled_ = true;
    bool query_pending_ = false;
    bool query_open_ = false;
    std::uint32_t driver_primitives_ = 0;
};

}  // namespace

IRenderer* create_gl_renderer() { return new GlRenderer(); }

}  // namespace eng

#else

namespace eng {
IRenderer* create_gl_renderer() { return nullptr; }  // build sem headers/contexto de GL
}  // namespace eng

#endif
