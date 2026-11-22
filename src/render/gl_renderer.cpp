// Backend OpenGL 4.6 core (ADR-001). É o único arquivo do projeto que pode falar GL.
//
// Chamada por frame: begin_frame -> set_camera -> clear -> draw_sprite xN -> end_frame.
// end_frame sobe os vértices de uma vez e emite **uma** chamada de desenho por faixa
// do batch (10 mil sprites com o mesmo atlas = 1 glDrawElements).
#define GL_GLEXT_PROTOTYPES 1

#include "render/IRenderer.h"

#if defined(ENGINE_HAVE_GL)

#include <GL/glcorearb.h>

#include <algorithm>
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
layout(location = 2) in vec4 iM0;
layout(location = 3) in vec4 iM1;
layout(location = 4) in vec4 iM2;
layout(location = 5) in vec4 iM3;
layout(location = 6) in vec4 iCor;
layout(location = 7) in vec2 aUV;
layout(location = 8) in vec4 aTangent;
uniform mat4 uModel;
uniform mat4 uViewProj;
uniform int uInstanciado;   // 1 = matriz/cor vêm das instâncias
uniform vec4 uCor;
out vec3 vNormal;
out vec3 vMundo;
out vec4 vCor;
out vec2 vUV;
out vec3 vTangent;
void main() {
    vUV = aUV;
    mat4 M = (uInstanciado == 1) ? mat4(iM0, iM1, iM2, iM3) : uModel;
    vTangent = mat3(M) * aTangent.xyz;
    vCor = (uInstanciado == 1) ? iCor : uCor;
    vNormal = mat3(M) * aNormal;   // normal em espaço de mundo (escala uniforme)
    vMundo = (M * vec4(aPos, 1.0)).xyz;
    gl_Position = uViewProj * M * vec4(aPos, 1.0);
}
)GLSL";

const char* kPresentVertexSrc = R"GLSL(
#version 460 core
out vec2 vUV;
void main() {
    // triângulo que cobre a tela (sem VBO)
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = (p + 1.0) * 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)GLSL";

const char* kCeuFragmentSrc = R"GLSL(
#version 460 core
in vec2 vUV;
uniform vec3 uCeuTopo;
uniform vec3 uCeuBase;
out vec4 oCor;
void main() {
    // degradê vertical suave (sem faixas): interpolação contínua de topo a base
    float t = clamp(vUV.y, 0.0, 1.0);
    vec3 c = mix(uCeuBase, uCeuTopo, pow(t, 0.85));
    oCor = vec4(c, 1.0);
}
)GLSL";

const char* kPresentFragmentSrc = R"GLSL(
#version 460 core
in vec2 vUV;
uniform sampler2D uLinear;
uniform float uExposicao;
uniform int uTonemap;   // 1 = ACES (Narkowicz)
uniform int uGama;      // 1 = converte para sRGB
out vec4 oCor;

// Narkowicz 2015 (ACES filmic aproximado)
vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// Transfer function sRGB exata (linear -> sRGB)
vec3 para_srgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    vec3 c = texture(uLinear, vUV).rgb * uExposicao;
    if (uTonemap == 1) c = aces(c);
    c = clamp(c, 0.0, 1.0);
    if (uGama == 1) c = para_srgb(c);
    oCor = vec4(c, 1.0);
}
)GLSL";

const char* kShadowVertexSrc = R"GLSL(
#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec4 iM0;
layout(location = 3) in vec4 iM1;
layout(location = 4) in vec4 iM2;
layout(location = 5) in vec4 iM3;
uniform mat4 uModel;
uniform mat4 uLightVP;
uniform int uInstanciado;
void main() {
    mat4 M = (uInstanciado == 1) ? mat4(iM0, iM1, iM2, iM3) : uModel;
    gl_Position = uLightVP * M * vec4(aPos, 1.0);
}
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
in vec4 vCor;              // material (rgb) + alpha
in vec2 vUV;
uniform sampler2D uTex3;   // textura base do material (quando existe)
uniform int uTemTex;       // 0 = só a cor
uniform sampler2D uMR;     // metallicRoughness: G = roughness, B = metallic
uniform sampler2D uNormalTex;
uniform sampler2D uEmissivoTex;
uniform int uTemMR, uTemNormal, uTemEmissivo;
uniform int uUsaPBR;
uniform float uMetallic, uRoughness, uNormalScale;
uniform float uUVEscala;   // tiling da textura (1 = sem repetir)
uniform int uPCFTaps;     // 1 = borda dura, 9 = PCF 3x3
uniform int uPCFRaio;     // raio em texels: 1 = 3x3, 2 = 5x5, 3 = 7x7
uniform vec3 uEmissivo;
uniform vec3 uCamPos;
in vec3 vTangent;
uniform vec3 uLuzDir;      // direção em que a luz viaja
uniform vec3 uLuzCor;      // cor da luz principal
uniform vec3 uLuz2Dir;     // segunda luz direcional (sem sombra)
uniform float uLuz2;       // intensidade da segunda luz (0 = desligada)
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
    if (uPCFTaps <= 1) {
        return (atual <= texture(uShadowMap, c.xy).r) ? 1.0 : 0.0;
    }
    // PCF em quadrado de raio uPCFRaio: dois lacos aninhados limitados pelo raio
    // (antes era um laco fixo -8..8 com 'continue', que varria 289 texels sempre).
    float soma = 0.0;
    float total = 0.0;
    for (int dx = -uPCFRaio; dx <= uPCFRaio; ++dx) {
        for (int dy = -uPCFRaio; dy <= uPCFRaio; ++dy) {
            float d = texture(uShadowMap, c.xy + vec2(dx, dy) * texel).r;
            soma += (atual <= d) ? 1.0 : 0.0;
            total += 1.0;
        }
    }
    return total > 0.0 ? soma / total : 1.0;
}

void main() {
    // Cor base (fator x textura) e normal (com normal map no espaço tangente).
    vec3 base = vCor.rgb;
    if (uTemTex == 1) base *= texture(uTex3, vUV).rgb;
    vec3 N = normalize(vNormal);
    if (uUsaPBR == 1 && uTemNormal == 1) {
        vec3 tn = texture(uNormalTex, vUV * uUVEscala).xyz * 2.0 - 1.0;
        tn.xy *= uNormalScale;
        vec3 T = normalize(vTangent);
        T = normalize(T - N * dot(N, T));
        vec3 B = normalize(cross(N, T));
        N = normalize(mat3(T, B, N) * normalize(tn));
    }

    float rough = uRoughness;
    float metal = uMetallic;
    if (uUsaPBR == 1 && uTemMR == 1) {
        vec3 mr = texture(uMR, vUV * uUVEscala).rgb;
        rough *= mr.g;
        metal *= mr.b;
    }
    rough = clamp(rough, 0.03, 1.0);
    metal = clamp(metal, 0.0, 1.0);

    vec3 L = -normalize(uLuzDir);
    vec3 V = normalize(uCamPos - vMundo);
    vec3 H = normalize(L + V);
    float ndl = max(dot(N, L), 0.0);
    float ndv = max(dot(N, V), 1e-4);
    float ndh = max(dot(N, H), 0.0);
    float vdh = max(dot(V, H), 0.0);
    float sombra = fator_sombra();

    float luz_total;
    vec3 cor_luz;
    if (uUsaPBR == 1) {
        // GGX (Trowbridge-Reitz) + Smith/Schlick + Fresnel de Schlick; single-scatter.
        float a = rough * rough;
        float a2 = a * a;
        float denom = ndh * ndh * (a2 - 1.0) + 1.0;
        float D = a2 / (3.14159265 * denom * denom);
        float k = (rough + 1.0) * (rough + 1.0) / 8.0;
        float Gv = ndv / (ndv * (1.0 - k) + k);
        float Gl = ndl / (ndl * (1.0 - k) + k);
        float G = Gv * Gl;
        vec3 F0 = mix(vec3(0.04), base, metal);
        vec3 F = F0 + (1.0 - F0) * pow(1.0 - vdh, 5.0);
        vec3 spec = D * G * F / max(4.0 * ndv * ndl, 1e-4);
        vec3 kd = (1.0 - F) * (1.0 - metal);
        vec3 difuso = kd * base / 3.14159265;
        vec3 contrib = (difuso + spec) * uLuzCor * ndl * sombra;
        // ambiente simples (sem IBL): só o difuso
        contrib += base * uAmbiente * (1.0 - metal);
        // segunda luz direcional (sem sombra), difusa
        vec3 L2 = -normalize(uLuz2Dir);
        float ndl2 = max(dot(N, L2), 0.0);
        contrib += base * ndl2 * uLuz2;
        if (uTemEmissivo == 1) contrib += texture(uEmissivoTex, vUV).rgb * uEmissivo;
        else contrib += uEmissivo;
        oCor = vec4(contrib, vCor.a);
        return;
    }

    float ndl2 = max(dot(N, -normalize(uLuz2Dir)), 0.0);      // caminho simples (como antes)
    float luz = uAmbiente + (1.0 - uAmbiente) * ndl * sombra + uLuz2 * ndl2;
    oCor = vec4(base * luz * uLuzCor, vCor.a);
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
            u3_luz2dir_ = glGetUniformLocation(program3d_, "uLuz2Dir");
            u3_luz2_ = glGetUniformLocation(program3d_, "uLuz2");
            u3_luzcor_ = glGetUniformLocation(program3d_, "uLuzCor");
            u3_tex3_ = glGetUniformLocation(program3d_, "uTex3");
            u3_temtex_ = glGetUniformLocation(program3d_, "uTemTex");
            u3_usepbr_ = glGetUniformLocation(program3d_, "uUsaPBR");
            u3_metal_ = glGetUniformLocation(program3d_, "uMetallic");
            u3_rough_ = glGetUniformLocation(program3d_, "uRoughness");
            u3_nscale_ = glGetUniformLocation(program3d_, "uNormalScale");
            u3_emissivo_ = glGetUniformLocation(program3d_, "uEmissivo");
            u3_mr_ = glGetUniformLocation(program3d_, "uMR");
            u3_norm_ = glGetUniformLocation(program3d_, "uNormalTex");
            u3_emitex_ = glGetUniformLocation(program3d_, "uEmissivoTex");
            u3_temmr_ = glGetUniformLocation(program3d_, "uTemMR");
            u3_temnorm_ = glGetUniformLocation(program3d_, "uTemNormal");
            u3_tememit_ = glGetUniformLocation(program3d_, "uTemEmissivo");
            u3_campos_ = glGetUniformLocation(program3d_, "uCamPos");
            u3_uvescala_ = glGetUniformLocation(program3d_, "uUVEscala");
            u3_pcf_ = glGetUniformLocation(program3d_, "uPCFTaps");
            u3_pcfraio_ = glGetUniformLocation(program3d_, "uPCFRaio");
            u3_cor4_ = glGetUniformLocation(program3d_, "uCor");
            u3_inst_ = glGetUniformLocation(program3d_, "uInstanciado");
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
            us_inst_ = glGetUniformLocation(program_shadow_, "uInstanciado");

            glCreateTextures(GL_TEXTURE_2D, 1, &shadow_tex_);
            if (const char* sm = std::getenv("ENGINE_SHADOW_MAPA")) {
                const int v = std::atoi(sm);
                if (v == 1024 || v == 2048 || v == 4096) shadow_size_ = v;
            }
            glTextureStorage2D(shadow_tex_, 1, GL_DEPTH_COMPONENT24, shadow_size_, shadow_size_);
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
            ENG_INFO("render", "shadow map %dx%d (uma luz direcional, PCF 3x3)", shadow_size_,
                     shadow_size_);
        }

        // Programa de apresentação (tone mapping + gama) e FBO de saída RGBA8.
        {
            const GLuint vs = compilar(GL_VERTEX_SHADER, kPresentVertexSrc);
            const GLuint fs = compilar(GL_FRAGMENT_SHADER, kPresentFragmentSrc);
            if (!vs || !fs) return false;
            program_present_ = glCreateProgram();
            glAttachShader(program_present_, vs);
            glAttachShader(program_present_, fs);
            glLinkProgram(program_present_);
            GLint ok = 0;
            glGetProgramiv(program_present_, GL_LINK_STATUS, &ok);
            glDeleteShader(vs);
            glDeleteShader(fs);
            if (!ok) {
                ENG_ERROR("render", "programa de apresentacao nao linkou");
                return false;
            }
            up_linear_ = glGetUniformLocation(program_present_, "uLinear");
            up_exposicao_ = glGetUniformLocation(program_present_, "uExposicao");
            up_tonemap_ = glGetUniformLocation(program_present_, "uTonemap");
            up_gama_ = glGetUniformLocation(program_present_, "uGama");
            glCreateVertexArrays(1, &vao_vazio_);
        }

        // Programa do céu (usado com o shader de vértice da apresentação).
        {
            const GLuint vs = compilar(GL_VERTEX_SHADER, kPresentVertexSrc);
            const GLuint fs = compilar(GL_FRAGMENT_SHADER, kCeuFragmentSrc);
            if (!vs || !fs) return false;
            program_ceu_ = glCreateProgram();
            glAttachShader(program_ceu_, vs);
            glAttachShader(program_ceu_, fs);
            glLinkProgram(program_ceu_);
            GLint ok = 0;
            glGetProgramiv(program_ceu_, GL_LINK_STATUS, &ok);
            glDeleteShader(vs);
            glDeleteShader(fs);
            if (!ok) {
                ENG_ERROR("render", "programa do ceu nao linkou");
                return false;
            }
            uc_topo_ = glGetUniformLocation(program_ceu_, "uCeuTopo");
            uc_base_ = glGetUniformLocation(program_ceu_, "uCeuBase");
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
        for (auto& kv : materiais_) {
            GLuint texs[4] = {kv.second.base, kv.second.mr, kv.second.normal, kv.second.emissivo};
            for (const GLuint t : texs) {
                if (t) glDeleteTextures(1, &t);
            }
        }
        materiais_.clear();
        for (auto& kv : meshes_) {
            if (kv.second.vao) glDeleteVertexArrays(1, &kv.second.vao);
            if (kv.second.vao_inst) glDeleteVertexArrays(1, &kv.second.vao_inst);
            if (kv.second.vbo) glDeleteBuffers(1, &kv.second.vbo);
            if (kv.second.ebo) glDeleteBuffers(1, &kv.second.ebo);
            if (kv.second.inst_vbo) glDeleteBuffers(1, &kv.second.inst_vbo);
        }
        meshes_.clear();
        if (saida_fbo_) glDeleteFramebuffers(1, &saida_fbo_);
        if (saida_tex_) glDeleteTextures(1, &saida_tex_);
        saida_fbo_ = saida_tex_ = 0;
        if (vao_vazio_) glDeleteVertexArrays(1, &vao_vazio_);
        vao_vazio_ = 0;
        if (program_ceu_) glDeleteProgram(program_ceu_);
        program_ceu_ = 0;
        if (program_present_) glDeleteProgram(program_present_);
        program_present_ = 0;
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
            stats_.draw_calls += mesh_color_frame_ + shadow_draws_frame_;
            mesh_color_frame_ = 0;
            shadow_draws_frame_ = 0;
        } else {
            stats_.draw_calls = draw_calls_frame_ + mesh_color_frame_ + shadow_draws_frame_;
            stats_.texture_switches = 0;
            mesh_color_frame_ = 0;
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
            // RGBA16F: o render trabalha em linear/HDR (valores acima de 1 existem de fato,
            // e é isso que o tone mapping comprime depois).
            glTextureStorage2D(target_tex_, 1, GL_RGBA16F, w, h);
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
        apresentado_ = false;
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
        // Se houve apresentação, o que vai para a janela é a imagem com tone mapping + gama.
        const GLuint fonte = (apresentado_ && saida_tex_) ? saida_tex_ : target_tex_;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (apresentado_ && saida_fbo_) ? saida_fbo_ : target_fbo_);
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

    std::uint32_t create_material(const MaterialDesc& d) override {
        auto subir = [&](const std::vector<std::uint8_t>& rgba, int w, int h,
                         bool srgb = false) -> GLuint {
            if (rgba.empty() || w <= 0 || h <= 0) return 0;
            GLuint t = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &t);
            glTextureStorage2D(t, 1, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTextureSubImage2D(t, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(t, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTextureParameteri(t, GL_TEXTURE_WRAP_T, GL_REPEAT);
            return t;
        };
        MaterialGpu m;
        // Cor entra como sRGB (a GPU lineariza na amostragem); dado (MR/normal) entra linear.
        m.base = subir(d.base_rgba, d.base_w, d.base_h, true);
        m.mr = subir(d.mr_rgba, d.mr_w, d.mr_h);
        m.normal = subir(d.normal_rgba, d.normal_w, d.normal_h);
        m.emissivo = subir(d.emissivo_rgba, d.emissivo_w, d.emissivo_h, true);
        m.metallic = d.metallic;
        m.roughness = d.roughness;
        m.normal_scale = d.normal_scale;
        m.uv_escala = d.uv_escala > 0.0f ? d.uv_escala : 1.0f;
        m.emissivo_cor = d.emissivo;
        const std::uint32_t id = next_material_++;
        materiais_[id] = m;
        ENG_INFO("render", "material %u: metal %.2f rough %.2f | mapas base=%u mr=%u normal=%u "
                 "emissivo=%u", id, d.metallic, d.roughness, m.base, m.mr, m.normal, m.emissivo);
        return id;
    }

    std::uint32_t create_mesh(const MeshData& mesh) override {
        if (!mesh.valido()) {
            ENG_ERROR("render", "mesh invalido (vertices=%zu indices=%zu)", mesh.vertices.size(),
                      mesh.indices.size());
            return 0;
        }
        MeshGpu g;
        g.index_count = static_cast<GLsizei>(mesh.indices.size());
        g.tem_uv = mesh.tem_uv();
        g.tem_tangente = mesh.tem_tangente();
        // Com UV o vértice vira pos(3) + normal(3) + uv(2) = 32 B; sem UV, 24 B.
        std::vector<float> vbo;
        const std::size_t n_vert = mesh.vertex_count();
        const int por_vertice = 6 + (g.tem_uv ? 2 : 0) + (g.tem_tangente ? 4 : 0);
        if (por_vertice > 6) {
            vbo.resize(n_vert * static_cast<std::size_t>(por_vertice));
            for (std::size_t i = 0; i < n_vert; ++i) {
                float* d = &vbo[i * static_cast<std::size_t>(por_vertice)];
                for (int c = 0; c < 6; ++c) d[c] = mesh.vertices[i * 6 + c];
                int o = 6;
                if (g.tem_uv) {
                    d[o++] = mesh.uvs[i * 2 + 0];
                    d[o++] = mesh.uvs[i * 2 + 1];
                }
                if (g.tem_tangente) {
                    d[o++] = mesh.tangents[i * 4 + 0];
                    d[o++] = mesh.tangents[i * 4 + 1];
                    d[o++] = mesh.tangents[i * 4 + 2];
                    d[o++] = mesh.tangents[i * 4 + 3];
                }
            }
        } else {
            vbo = mesh.vertices;
        }
        g.stride = por_vertice * 4;
        g.vertex_count = n_vert;
        glCreateBuffers(1, &g.vbo);
        // DYNAMIC_STORAGE: o skin reescreve estes vértices todo frame (update_mesh).
        glNamedBufferStorage(g.vbo, static_cast<GLsizeiptr>(vbo.size() * sizeof(float)),
                             vbo.data(), GL_DYNAMIC_STORAGE_BIT);
        glCreateBuffers(1, &g.ebo);
        glNamedBufferStorage(g.ebo,
                             static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                             mesh.indices.data(), 0);
        // VAO "simples": só posição e normal.
        glCreateVertexArrays(1, &g.vao);
        glVertexArrayVertexBuffer(g.vao, 0, g.vbo, 0, g.stride);
        glVertexArrayElementBuffer(g.vao, g.ebo);
        glEnableVertexArrayAttrib(g.vao, 0);
        glVertexArrayAttribFormat(g.vao, 0, 3, GL_FLOAT, GL_FALSE, 0);
        glVertexArrayAttribBinding(g.vao, 0, 0);
        glEnableVertexArrayAttrib(g.vao, 1);
        glVertexArrayAttribFormat(g.vao, 1, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float));
        glVertexArrayAttribBinding(g.vao, 1, 0);
        if (g.tem_uv) {
            glEnableVertexArrayAttrib(g.vao, 7);
            glVertexArrayAttribFormat(g.vao, 7, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float));
            glVertexArrayAttribBinding(g.vao, 7, 0);
        }
        if (g.tem_tangente) {
            glEnableVertexArrayAttrib(g.vao, 8);
            glVertexArrayAttribFormat(g.vao, 8, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float));
            glVertexArrayAttribBinding(g.vao, 8, 0);
        }

        // VAO de instância: mesma geometria + matriz e cor por instância (divisor 1).
        glCreateBuffers(1, &g.inst_vbo);
        g.inst_capacity = 256;
        glNamedBufferData(g.inst_vbo,
                          static_cast<GLsizeiptr>(g.inst_capacity * kInstanceBytes), nullptr,
                          GL_DYNAMIC_DRAW);
        glCreateVertexArrays(1, &g.vao_inst);
        glVertexArrayVertexBuffer(g.vao_inst, 0, g.vbo, 0, g.stride);
        glVertexArrayElementBuffer(g.vao_inst, g.ebo);
        glEnableVertexArrayAttrib(g.vao_inst, 0);
        glVertexArrayAttribFormat(g.vao_inst, 0, 3, GL_FLOAT, GL_FALSE, 0);
        glVertexArrayAttribBinding(g.vao_inst, 0, 0);
        glEnableVertexArrayAttrib(g.vao_inst, 1);
        glVertexArrayAttribFormat(g.vao_inst, 1, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float));
        glVertexArrayAttribBinding(g.vao_inst, 1, 0);
        if (g.tem_uv) {
            glEnableVertexArrayAttrib(g.vao_inst, 7);
            glVertexArrayAttribFormat(g.vao_inst, 7, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float));
            glVertexArrayAttribBinding(g.vao_inst, 7, 0);
        }
        if (g.tem_tangente) {
            glEnableVertexArrayAttrib(g.vao_inst, 8);
            glVertexArrayAttribFormat(g.vao_inst, 8, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float));
            glVertexArrayAttribBinding(g.vao_inst, 8, 0);
        }
        glVertexArrayVertexBuffer(g.vao_inst, 1, g.inst_vbo, 0, kInstanceBytes);
        for (int i = 0; i < 4; ++i) {  // matriz 4x4 em 4 atributos
            glEnableVertexArrayAttrib(g.vao_inst, 2 + i);
            glVertexArrayAttribFormat(g.vao_inst, 2 + i, 4, GL_FLOAT, GL_FALSE,
                                      i * 4 * sizeof(float));
            glVertexArrayAttribBinding(g.vao_inst, 2 + i, 1);
            glVertexArrayBindingDivisor(g.vao_inst, 1, 1);
        }
        glEnableVertexArrayAttrib(g.vao_inst, 6);  // cor + alpha
        glVertexArrayAttribFormat(g.vao_inst, 6, 4, GL_FLOAT, GL_FALSE, 16 * sizeof(float));
        glVertexArrayAttribBinding(g.vao_inst, 6, 1);
        glVertexArrayBindingDivisor(g.vao_inst, 1, 1);

        const std::uint32_t id = next_mesh_++;
        meshes_[id] = g;
        ENG_INFO("render", "mesh %u: %zu vertices, %zu indices", id, mesh.vertex_count(),
                 mesh.indices.size());
        return id;
    }

    bool update_mesh(std::uint32_t mesh_id, const MeshData& mesh) override {
        const auto it = meshes_.find(mesh_id);
        if (it == meshes_.end() || !mesh.valido()) return false;
        MeshGpu& g = it->second;
        if (mesh.vertex_count() != g.vertex_count) {
            ENG_ERROR("render", "update_mesh: %zu vertices no mesh %u (esperado %zu)",
                      mesh.vertex_count(), mesh_id, g.vertex_count);
            return false;
        }
        std::vector<float> vbo;
        const int por_vertice = g.stride / 4;
        if (por_vertice > 6) {
            vbo.resize(mesh.vertex_count() * static_cast<std::size_t>(por_vertice));
            for (std::size_t i = 0; i < mesh.vertex_count(); ++i) {
                float* d = &vbo[i * static_cast<std::size_t>(por_vertice)];
                for (int c = 0; c < 6; ++c) d[c] = mesh.vertices[i * 6 + c];
                int o = 6;
                if (g.tem_uv && mesh.tem_uv()) {
                    d[o++] = mesh.uvs[i * 2 + 0];
                    d[o++] = mesh.uvs[i * 2 + 1];
                }
                if (g.tem_tangente && mesh.tem_tangente()) {
                    d[o++] = mesh.tangents[i * 4 + 0];
                    d[o++] = mesh.tangents[i * 4 + 1];
                    d[o++] = mesh.tangents[i * 4 + 2];
                    d[o++] = mesh.tangents[i * 4 + 3];
                }
            }
        } else {
            vbo = mesh.vertices;
        }
        glNamedBufferSubData(g.vbo, 0, static_cast<GLsizeiptr>(vbo.size() * sizeof(float)),
                             vbo.data());
        return true;
    }

    bool begin_3d(const Camera3D& cam) override {
        if (!program3d_) return false;
        cam3d_ = cam;
        frame_op_.clear();
        frame_tr_.clear();
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);  // a cor já foi limpa pelo clear()
        return true;
    }

    void draw_mesh(std::uint32_t mesh_id, const Mat4& model, const Color& cor) override {
        MeshInstance mi;
        mi.model = model;
        mi.cor = cor;
        mi.alpha = cor.a;
        registrar(mesh_id, &mi, 1);
    }

    void draw_mesh_instanced(std::uint32_t mesh_id, const MeshInstance* dados,
                             std::size_t n) override {
        if (!dados || n == 0) return;
        registrar(mesh_id, dados, n);
    }

    void set_shadow_enabled(bool on) override {
        shadow_enabled_ = on;
        ENG_INFO("render", "sombra %s", on ? "ligada" : "desligada");
    }

    void set_light(const Vec3& direcao, const Color& cor) override {
        const float len = glm::length(direcao);
        if (len > 1e-6f) luz_dir_ = direcao / len;
        luz_cor_ = cor;
    }

    void set_second_light(float intensidade) override {
        luz2_ = intensidade < 0.0f ? 0.0f : intensidade;
    }

    void finish() override { glFinish(); }

    void end_3d() override {
        ordenar_transparentes();
        desenhar_sombra();
        desenhar_cor();
        frame_op_.clear();
        frame_tr_.clear();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glBindVertexArray(0);
    }

    void desenhar_ceu(const Color& topo, const Color& base) override {
        if (!program_ceu_ || !vao_vazio_ || !target_fbo_) return;
        glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
        glViewport(0, 0, target_w_, target_h_);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glUseProgram(program_ceu_);
        glUniform3f(uc_topo_, topo.r, topo.g, topo.b);
        glUniform3f(uc_base_, base.r, base.g, base.b);
        glBindVertexArray(vao_vazio_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);
    }

    bool apresentar(float exposicao) override {
        if (!program_present_ || !target_tex_ || target_w_ <= 0) return false;
        // Cria/redimensiona o alvo de saída RGBA8 no tamanho do alvo linear.
        if (!saida_fbo_ || saida_w_ != target_w_ || saida_h_ != target_h_) {
            if (saida_fbo_) glDeleteFramebuffers(1, &saida_fbo_);
            if (saida_tex_) glDeleteTextures(1, &saida_tex_);
            saida_fbo_ = saida_tex_ = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &saida_tex_);
            glTextureStorage2D(saida_tex_, 1, GL_RGBA8, target_w_, target_h_);
            glTextureParameteri(saida_tex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(saida_tex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glCreateFramebuffers(1, &saida_fbo_);
            glNamedFramebufferTexture(saida_fbo_, GL_COLOR_ATTACHMENT0, saida_tex_, 0);
            saida_w_ = target_w_;
            saida_h_ = target_h_;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, saida_fbo_);
        glViewport(0, 0, saida_w_, saida_h_);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glUseProgram(program_present_);
        glBindTextureUnit(0, target_tex_);
        glUniform1i(up_linear_, 0);
        glUniform1f(up_exposicao_, exposicao > 0.0f ? exposicao : 1.0f);
        glUniform1i(up_tonemap_, tonemap_ ? 1 : 0);
        glUniform1i(up_gama_, gama_ ? 1 : 0);
        glBindVertexArray(vao_vazio_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        apresentado_ = true;
        // volta para o alvo linear (quem chamou decide o próximo passo)
        glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
        glViewport(0, 0, target_w_, target_h_);
        return true;
    }

    bool ler_apresentado(int x, int y, int w, int h, std::uint8_t* rgba) override {
        if (!apresentado_ || !saida_fbo_ || !rgba) return false;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, saida_fbo_);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return true;
    }

    void set_pcf(int taps) override { pcf_taps_ = taps == 1 ? 1 : 9; }

    void set_pcf_raio(int texels) override {
        pcf_raio_ = texels < 1 ? 1 : (texels > 8 ? 8 : texels);
    }

    void set_luz_ortho(float meia_largura) override {
        luz_ortho_ = meia_largura < 0.5f ? 0.5f : (meia_largura > 32.0f ? 32.0f : meia_largura);
    }

    void set_ambiente(float valor) override {
        ambiente_ = valor < 0.0f ? 0.0f : (valor > 1.0f ? 1.0f : valor);
    }

    bool begin_ui() override {
        if (!apresentado_ || !saida_fbo_) return false;
        glBindFramebuffer(GL_FRAMEBUFFER, saida_fbo_);
        glViewport(0, 0, saida_w_, saida_h_);
        batch_.begin();
        ui_ = true;
        return true;
    }

    void end_ui() override {
        if (!ui_) return;
        ui_ = false;
        // Só submete o lote 2D no alvo de saída; stats/query do frame continuam intactos.
        const int guarda = draw_calls_frame_;
        batch_.end();
        emit_draws();
        draw_calls_frame_ = guarda;
        glBindFramebuffer(GL_FRAMEBUFFER, target_fbo_);
        glViewport(0, 0, target_w_, target_h_);
    }

    void set_tonemap(bool ligado) override { tonemap_ = ligado; }
    void set_gama(bool ligado) override { gama_ = ligado; }
    bool tonemap_ativo() const { return tonemap_; }
    bool gama_ativa() const { return gama_; }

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
    struct MaterialGpu {
        GLuint base = 0, mr = 0, normal = 0, emissivo = 0;
        float metallic = 0.0f, roughness = 0.6f, normal_scale = 1.0f;
        float uv_escala = 1.0f;
        Color emissivo_cor{0.0f, 0.0f, 0.0f, 1.0f};
    };

    struct MeshGpu {
        GLuint vao = 0;
        GLuint vao_inst = 0;
        GLuint vbo = 0;
        GLuint ebo = 0;
        GLuint inst_vbo = 0;
        std::size_t inst_capacity = 0;
        GLsizei index_count = 0;
        bool tem_uv = false;
        bool tem_tangente = false;
        int stride = 0;
        std::size_t vertex_count = 0;
    };

    static constexpr int kInstanceFloats = 20;  // mat4 (16) + cor rgba (4)
    static constexpr int kInstanceBytes = kInstanceFloats * 4;

    struct Chunk {
        std::uint32_t mesh = 0;
        std::vector<MeshInstance> inst;
        float dist = 0.0f;  // só para transparência
    };

    void registrar(std::uint32_t mesh, const MeshInstance* dados, std::size_t n) {
        if (meshes_.find(mesh) == meshes_.end()) return;
        if (n == 1 && dados[0].alpha >= 0.999f) {
            // Uma chamada de draw_mesh = um chunk = uma chamada de desenho (sem juntar:
            // o número medido tem que ser o número de glDraw* emitidos).
            Chunk c;
            c.mesh = mesh;
            c.inst.push_back(dados[0]);
            frame_op_.push_back(std::move(c));
            return;
        }
        bool todos_opacos = true;
        for (std::size_t i = 0; i < n; ++i) {
            if (dados[i].alpha < 0.999f) todos_opacos = false;
        }
        if (todos_opacos) {
            Chunk c;
            c.mesh = mesh;
            for (std::size_t i = 0; i < n; ++i) c.inst.push_back(dados[i]);
            frame_op_.push_back(std::move(c));
            return;
        }
        // Transparente: 1 objeto por chunk (a ordem é decidida no end_3d).
        for (std::size_t i = 0; i < n; ++i) {
            Chunk c;
            c.mesh = mesh;
            c.inst.push_back(dados[i]);
            const Vec3 p(dados[i].model[3]);
            c.dist = glm::length(p - cam3d_.eye());
            frame_tr_.push_back(std::move(c));
        }
    }

    void ordenar_transparentes() {
        // De trás para frente: quem está mais longe da câmera desenha primeiro.
        std::stable_sort(frame_tr_.begin(), frame_tr_.end(),
                         [](const Chunk& a, const Chunk& b) { return a.dist > b.dist; });
    }

    void enviar_instancias(MeshGpu& g, const std::vector<MeshInstance>& inst, bool sombra) {
        const TextureId tex = inst.empty() ? kTextureDefault : inst[0].textura;
        const std::uint32_t mat_id = inst.empty() ? 0u : inst[0].material;
        if (!sombra && program3d_) {
            const bool usar = g.tem_uv && tex != kTextureDefault;
            glUniform1i(u3_temtex_, usar ? 1 : 0);
            if (usar) {
                glBindTextureUnit(2, gl_texture_for(tex));
                glUniform1i(u3_tex3_, 2);
            }
            const auto it = materiais_.find(mat_id);
            if (mat_id != 0 && it != materiais_.end()) {
                const MaterialGpu& m = it->second;
                glUniform1i(u3_usepbr_, 1);
                glUniform1f(u3_metal_, m.metallic);
                glUniform1f(u3_rough_, m.roughness);
                glUniform1f(u3_nscale_, m.normal_scale);
                glUniform1f(u3_uvescala_, m.uv_escala);
                glUniform3f(u3_emissivo_, m.emissivo_cor.r, m.emissivo_cor.g, m.emissivo_cor.b);
                glUniform1i(u3_temmr_, m.mr != 0 ? 1 : 0);
                glUniform1i(u3_temnorm_, m.normal != 0 ? 1 : 0);
                glUniform1i(u3_tememit_, m.emissivo != 0 ? 1 : 0);
                if (m.mr) {
                    glBindTextureUnit(3, m.mr);
                    glUniform1i(u3_mr_, 3);
                }
                if (m.normal) {
                    glBindTextureUnit(4, m.normal);
                    glUniform1i(u3_norm_, 4);
                }
                if (m.emissivo) {
                    glBindTextureUnit(5, m.emissivo);
                    glUniform1i(u3_emitex_, 5);
                }
                if (m.base && g.tem_uv) {
                    glBindTextureUnit(2, m.base);
                    glUniform1i(u3_tex3_, 2);
                    glUniform1i(u3_temtex_, 1);
                }
            } else {
                glUniform1i(u3_usepbr_, 0);
            }
        }
        if (inst.size() > g.inst_capacity) {
            g.inst_capacity = inst.size() * 2;
            glNamedBufferData(g.inst_vbo,
                              static_cast<GLsizeiptr>(g.inst_capacity * kInstanceBytes), nullptr,
                              GL_DYNAMIC_DRAW);
        }
        std::vector<float> buf(inst.size() * kInstanceFloats);
        for (std::size_t i = 0; i < inst.size(); ++i) {
            float* d = &buf[i * kInstanceFloats];
            const Mat4& m = inst[i].model;
            for (int c = 0; c < 4; ++c) {
                for (int r = 0; r < 4; ++r) d[c * 4 + r] = m[c][r];
            }
            d[16] = inst[i].cor.r;
            d[17] = inst[i].cor.g;
            d[18] = inst[i].cor.b;
            d[19] = inst[i].alpha;
        }
        glNamedBufferSubData(g.inst_vbo, 0, static_cast<GLsizeiptr>(buf.size() * sizeof(float)),
                             buf.data());
        glBindVertexArray(g.vao_inst);
        glDrawElementsInstanced(GL_TRIANGLES, g.index_count, GL_UNSIGNED_INT, nullptr,
                                static_cast<GLsizei>(inst.size()));
        if (sombra) {
            ++shadow_draws_frame_;
        } else {
            ++mesh_color_frame_;
        }
    }

    void desenhar_sombra() {
        if (!shadow_enabled_ || frame_op_.empty() || !shadow_fbo_ || !program_shadow_) return;
        const Vec3 dir = luz_dir_;
        const Vec3 olho = -dir * 18.0f;
        const Mat4 v = glm::lookAt(olho, Vec3(0.0f), Vec3(0.0f, 1.0f, 0.0f));
        const Mat4 pr = glm::ortho(-luz_ortho_, luz_ortho_, -luz_ortho_, luz_ortho_, 0.1f, 40.0f);
        light_vp_ = pr * v;

        glBindFramebuffer(GL_FRAMEBUFFER, shadow_fbo_);
        glViewport(0, 0, shadow_size_, shadow_size_);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.0f, 4.0f);
        glUseProgram(program_shadow_);
        glUniformMatrix4fv(us_lightvp_, 1, GL_FALSE, &light_vp_[0][0]);
        glUniform1i(us_inst_, 1);
        for (const Chunk& c : frame_op_) {
            const auto it = meshes_.find(c.mesh);
            if (it == meshes_.end()) continue;
            enviar_instancias(it->second, c.inst, true);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, target_active_ ? target_fbo_ : 0);
        glViewport(0, 0, target_w_ > 0 ? target_w_ : 1280, target_h_ > 0 ? target_h_ : 720);
    }

    void preparar_cor() {
        glUseProgram(program3d_);
        const Mat4 vp = cam3d_.view_proj();
        glUniformMatrix4fv(u3_viewproj_, 1, GL_FALSE, &vp[0][0]);
        glUniformMatrix4fv(u3_lightvp_, 1, GL_FALSE, &light_vp_[0][0]);
        glUniform3f(u3_luz_, luz_dir_.x, luz_dir_.y, luz_dir_.z);
        glUniform3f(u3_luzcor_, luz_cor_.r, luz_cor_.g, luz_cor_.b);
        const Vec3 olho = cam3d_.eye();
        glUniform3f(u3_campos_, olho.x, olho.y, olho.z);
        glUniform3f(u3_luz2dir_, 0.35f, -0.5f, -1.0f);  // segunda luz, da frente
        glUniform1f(u3_luz2_, luz2_);
        glUniform1f(u3_amb_, ambiente_);
        glUniform1i(u3_temsombra_, shadow_enabled_ ? 1 : 0);
        glUniform1i(u3_pcf_, pcf_taps_);
        glUniform1i(u3_pcfraio_, pcf_raio_);
        glUniform1f(u3_bias_, 0.0025f);
        glBindTextureUnit(1, shadow_tex_);
        glUniform1i(u3_sombra_, 1);
    }

    void desenhar_cor() {
        if ((frame_op_.empty() && frame_tr_.empty()) || !program3d_) return;
        preparar_cor();
        // Opacos: teste e escrita de profundidade normais.
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glUniform1i(u3_inst_, 1);
        for (const Chunk& c : frame_op_) {
            const auto it = meshes_.find(c.mesh);
            if (it == meshes_.end()) continue;
            enviar_instancias(it->second, c.inst, false);
        }
        // Transparentes: já ordenados de trás para frente, sem escrever profundidade.
        if (!frame_tr_.empty()) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            for (const Chunk& c : frame_tr_) {
                const auto it = meshes_.find(c.mesh);
                if (it == meshes_.end()) continue;
                enviar_instancias(it->second, c.inst, false);
            }
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }

    static constexpr std::size_t max_quads_ = 16384;
    // Padrão do mapa de sombra: 2048. ENGINE_SHADOW_MAPA=1024|2048|4096 permite medir o
    // custo de cada tamanho (foi assim que o padrão foi escolhido; ver docs/M5.md).
    static constexpr int kShadowSize = 2048;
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
    GLint u3_luz2dir_ = -1;
    GLint u3_luz2_ = -1;
    GLint u3_luzcor_ = -1;
    GLint u3_tex3_ = -1;
    GLint u3_temtex_ = -1;
    GLint u3_usepbr_ = -1;
    GLint u3_metal_ = -1;
    GLint u3_rough_ = -1;
    GLint u3_nscale_ = -1;
    GLint u3_emissivo_ = -1;
    GLint u3_mr_ = -1;
    GLint u3_norm_ = -1;
    GLint u3_emitex_ = -1;
    GLint u3_temmr_ = -1;
    GLint u3_temnorm_ = -1;
    GLint u3_tememit_ = -1;
    GLint u3_campos_ = -1;
    GLint u3_uvescala_ = -1;
    GLint u3_pcf_ = -1;
    GLint u3_pcfraio_ = -1;
    GLint u3_cor4_ = -1;
    GLint u3_inst_ = -1;
    GLint us_inst_ = -1;
    GLuint depth_rb_ = 0;
    GLuint program_present_ = 0;
    GLint up_linear_ = -1;
    GLint up_exposicao_ = -1;
    GLint up_tonemap_ = -1;
    GLint up_gama_ = -1;
    GLuint vao_vazio_ = 0;
    GLuint saida_fbo_ = 0;
    GLuint saida_tex_ = 0;
    int saida_w_ = 0;
    int saida_h_ = 0;
    bool apresentado_ = false;
    bool tonemap_ = true;
    bool gama_ = true;
    bool ui_ = false;
    float ambiente_ = 0.06f;
    int pcf_taps_ = 9;
    int pcf_raio_ = 1;
    float luz_ortho_ = 8.0f;
    int shadow_size_ = kShadowSize;
    GLuint program_ceu_ = 0;
    GLint uc_topo_ = -1;
    GLint uc_base_ = -1;
    GLuint program_shadow_ = 0;
    GLint us_model_ = -1;
    GLint us_lightvp_ = -1;
    GLuint shadow_tex_ = 0;
    GLuint shadow_fbo_ = 0;
    Mat4 light_vp_{1.0f};
    bool shadow_enabled_ = true;
    int shadow_draws_frame_ = 0;
    std::vector<Chunk> frame_op_;
    std::vector<Chunk> frame_tr_;
    float luz2_ = 0.35f;
    Vec3 luz_dir_{-0.55f, -1.0f, -0.35f};
    Color luz_cor_{1.0f, 1.0f, 1.0f, 1.0f};
    int mesh_color_frame_ = 0;
    std::uint32_t next_mesh_ = 1;
    Camera3D cam3d_;
    std::unordered_map<std::uint32_t, MeshGpu> meshes_;
    std::unordered_map<std::uint32_t, MaterialGpu> materiais_;
    std::uint32_t next_material_ = 1;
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
