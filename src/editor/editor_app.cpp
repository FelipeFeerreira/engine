// Editor do M3a: SDL3 + OpenGL 4.6 + Dear ImGui (dock, hierarquia, inspetor, play).
//
// Este arquivo é a única parte da engine que conhece ImGui. O estado e as regras estão
// em editor.cpp (testável); aqui é layout, entrada e ordem de desenho do frame:
//   1. limpa o framebuffer inteiro;
//   2. monta a UI do ImGui (e guarda o retângulo do painel "Jogo");
//   3. desenha o mundo (cena ou Pong) recortado nesse retângulo, por baixo do ImGui;
//   4. desenha o ImGui por cima.
//
// O GL aqui vem por SDL_GL_GetProcAddress, sem header: o backend OpenGL do ImGui usa o
// mesmo libGL do sistema (ver o bloco ENGINE_IMGUI_SYSTEM_GL em imconfig.h).
#include "editor/editor.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/log.h"
#include "core/profiler.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl3.h"
#include "editor/probe.h"
#include "render/IRenderer.h"
#include "render/atlas.h"
#include "render/capture.h"
#include "render/gltf.h"
#include "render/image.h"
#include "render/mesh.h"

namespace eng {
namespace {

// --- GL por ponteiro (sem header neste TU, para não brigar com o loader do ImGui) ---
using PFN_Viewport = void (*)(int, int, int, int);
using PFN_Scissor = void (*)(int, int, int, int);
using PFN_Enable = void (*)(unsigned int);
using PFN_Clear = void (*)(unsigned int);
using PFN_ClearColor = void (*)(float, float, float, float);

struct Gl {
    PFN_Viewport viewport = nullptr;
    PFN_Scissor scissor = nullptr;
    PFN_Enable enable = nullptr;
    PFN_Enable disable = nullptr;
    PFN_Clear clear = nullptr;
    PFN_ClearColor clear_color = nullptr;

    template <typename T>
    T load(const char* nome) {
        return reinterpret_cast<T>(SDL_GL_GetProcAddress(nome));
    }

    bool init() {
        viewport = load<PFN_Viewport>("glViewport");
        scissor = load<PFN_Scissor>("glScissor");
        enable = load<PFN_Enable>("glEnable");
        disable = load<PFN_Enable>("glDisable");
        clear = load<PFN_Clear>("glClear");
        clear_color = load<PFN_ClearColor>("glClearColor");
        return viewport && scissor && enable && disable && clear && clear_color;
    }
};
constexpr unsigned int kGL_SCISSOR_TEST = 0x0C11;
// Resolução interna do jogo: independente do tamanho do painel (é o ponto do FBO).
constexpr int kGameW = 1280;
// Passo do grid snap do gizmo (unidades de mundo).
constexpr float kGridSnap = 10.0f;
constexpr int kGameH = 720;
constexpr unsigned int kGL_COLOR_BUFFER_BIT = 0x00004000;

struct PainelRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool valido() const { return w > 8.0f && h > 8.0f; }
};

PainelRect g_painel_jogo;
bool g_quer_sair = false;
bool g_salvar_pedido = false;
bool g_novo_pedido = false;
bool g_toggle_play = false;
bool g_undo_pedido = false;
bool g_hover_jogo = false;
bool g_apagar_pedido = false;
bool g_redo_pedido = false;

void painel_hierarquia(Editor& ed) {
    ImGui::Begin("Hierarquia");
    ImGui::TextDisabled("%zu entidades", ed.scene().count());
    ImGui::Separator();
    if (ImGui::Button("+ Entidade")) ed.create_entity("entidade");
    ImGui::SameLine();
    if (ImGui::Button("Apagar")) ed.delete_selecionadas();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu selecionada(s)", ed.selecao().size());
    ImGui::Separator();

    for (std::size_t i = 0; i < ed.scene().capacity(); ++i) {
        const EntityId id = ed.scene().id_at(i);
        if (!ed.scene().alive(id)) continue;
        const bool tem_sprite = ed.scene().has_sprite(id);
        const std::string rotulo = "#" + std::to_string(id) + "  " + ed.scene().name(id) +
                                   (tem_sprite ? "  (sprite)" : "  (vazio)");
        if (ImGui::Selectable(rotulo.c_str(), ed.is_selected(id))) {
            const bool shift = ImGui::GetIO().KeyShift;
            if (shift) {
                ed.toggle_select(id);
            } else {
                ed.select(id);
            }
        }
    }
    ImGui::End();
}

void painel_inspetor(Editor& ed) {
    ImGui::Begin("Inspetor");
    const EntityId id = ed.selected();
    if (id == kNoEntity || !ed.scene().alive(id)) {
        ImGui::TextDisabled("selecione uma entidade na hierarquia");
        ImGui::End();
        return;
    }

    char nome[128] = {};
    std::snprintf(nome, sizeof nome, "%s", ed.scene().name(id).c_str());
    if (ImGui::InputText("nome", nome, sizeof nome)) {
        ed.scene().set_name(id, nome);
        ed.mark_dirty();
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();

    if (Transform2D* t = ed.scene().transform(id)) {
        float pos[2] = {t->pos.x, t->pos.y};
        if (ImGui::DragFloat2("posicao", pos, 1.0f)) {
            t->pos = Vec2(pos[0], pos[1]);
            ed.mark_dirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
        float tam[2] = {t->size.x, t->size.y};
        if (ImGui::DragFloat2("tamanho", tam, 1.0f, 1.0f, 4096.0f)) {
            t->size = Vec2(tam[0], tam[1]);
            ed.mark_dirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
        // rotação em graus: o batch gira os 4 cantos no render (ver sprite_batch.cpp)
        if (ImGui::DragFloat("rotacao (graus)", &t->rot, 0.5f, -360.0f, 360.0f)) ed.mark_dirty();
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
    }

    bool tem_sprite = ed.scene().has_sprite(id);
    if (ImGui::Checkbox("sprite", &tem_sprite)) {
        if (tem_sprite) {
            ed.scene().add_sprite(id);
        } else {
            ed.scene().remove_sprite(id);
        }
        ed.commit_undo();
    }
    if (SpriteComp* sp = ed.scene().sprite(id)) {
        if (ImGui::SliderInt("tile", &sp->tile, 0, 15)) {
            sp->tile &= 15;
            ed.mark_dirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
        if (ImGui::SliderInt("layer", &sp->layer, 0, 8)) ed.mark_dirty();
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
        float cor[4] = {sp->color.r, sp->color.g, sp->color.b, sp->color.a};
        if (ImGui::ColorEdit4("cor", cor)) {
            sp->color = Color{cor[0], cor[1], cor[2], cor[3]};
            ed.mark_dirty();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) ed.commit_undo();
        ImGui::TextDisabled("textura: %u", sp->texture);
    }

    ImGui::Separator();
    if (const EntityId pai = ed.scene().parent(id); pai != kNoEntity) {
        ImGui::TextDisabled("pai: #%u %s", pai, ed.scene().name(pai).c_str());
    } else {
        ImGui::TextDisabled("pai: nenhum (raiz)");
    }

    ImGui::Separator();
    ImGui::TextDisabled("camera da cena: %.0f, %.0f  zoom %.2f", ed.scene().camera().pos.x,
                        ed.scene().camera().pos.y, ed.scene().camera().zoom);
    ImGui::End();
}

void painel_jogo(Editor& ed) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Size.x * 0.22f, 40.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x * 0.56f, vp->Size.y - 140.0f),
                             ImGuiCond_FirstUseEver);
    // Sem fundo: o mundo é desenhado antes e aparece por baixo do painel.
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::Begin("Jogo", nullptr, ImGuiWindowFlags_NoBackground);
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 tam = ImGui::GetWindowSize();
    g_painel_jogo = PainelRect{pos.x, pos.y, tam.x, tam.y};

    g_hover_jogo = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (ed.playing()) {
        ImGui::Text("PLAY  |  %d x %d  |  alvo %d  |  ticks %lld%s", ed.pong().score_player(),
                    ed.pong().score_ai(), ed.pong().target_score, ed.pong().ticks(),
                    ed.dirty() ? "  |  (nao salvo)" : "");
        bool ap = ed.autoplay();
        if (ImGui::Checkbox("autoplay (o bot joga)", &ap)) ed.set_autoplay(ap);
        ImGui::SameLine();
        ImGui::TextDisabled(ed.autoplay() ? "bot na raquete esquerda"
                                          : "teclado: setas ou W/S");
    } else if (ed.view_3d()) {
        ImGui::Text("3D  |  yaw %.0f  pitch %.0f  dist %.1f%s", ed.camera3d().yaw(),
                    ed.camera3d().pitch(), ed.camera3d().distance(),
                    ed.dirty() ? "  |  (nao salvo)" : "");
    } else {
        ImGui::Text("EDICAO  |  %zu entidades  |  camera %.0f, %.0f%s", ed.scene().count(),
                    ed.camera().position().x, ed.camera().position().y,
                    ed.dirty() ? "  |  (nao salvo)" : "");
    }
    ImGui::End();
    ImGui::PopStyleColor();
}

void barra_de_menu(Editor& ed) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Arquivo")) {
        if (ImGui::MenuItem("Nova cena", "Ctrl+N")) g_novo_pedido = true;
        if (ImGui::MenuItem("Salvar", "Ctrl+S")) g_salvar_pedido = true;
        if (ImGui::MenuItem("Sair", "Esc")) g_quer_sair = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Editar")) {
        if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, ed.undo_count() > 0)) g_undo_pedido = true;
        if (ImGui::MenuItem("Refazer", "Ctrl+Y", false, ed.redo_count() > 0)) g_redo_pedido = true;
        ImGui::Separator();
        ImGui::TextDisabled("pilha: %zu para desfazer, %zu para refazer", ed.undo_count(),
                            ed.redo_count());
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Play")) {
        if (ImGui::MenuItem(ed.playing() ? "Parar" : "Play-in-editor", "F5")) g_toggle_play = true;
        ImGui::EndMenu();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("| %s%s", ed.scene_path.c_str(), ed.dirty() ? "  (nao salvo)" : "");
    ImGui::EndMainMenuBar();
}

void barra_de_status(Editor& ed) {
    ImGui::SetNextWindowPos(ImVec2(10, 760), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(1380, 80), ImGuiCond_FirstUseEver);
    ImGui::Begin("Status", nullptr, ImGuiWindowFlags_NoCollapse);
    ImGui::TextWrapped("%s", ed.status().c_str());
    const char* modo = ed.gizmo_mode() == GizmoMode::Translate
                           ? "mover (1)"
                           : (ed.gizmo_mode() == GizmoMode::Rotate ? "girar (2)" : "escalar (3)");
    ImGui::TextDisabled("gizmo: %s | 4 alterna 2D/3D | shift+clique soma | Delete apaga | "
                        "F5 play | Ctrl+S salva | Ctrl+Z/Y desfaz | Esc sai",
                        modo);
    ImGui::End();
}

}  // namespace

int run_editor(const EditorOptions& opts) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        ENG_ERROR("editor", "SDL_Init falhou: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_Window* janela = SDL_CreateWindow("engine — editor", opts.width, opts.height,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!janela) {
        ENG_ERROR("editor", "SDL_CreateWindow falhou: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_GLContext gl_ctx = SDL_GL_CreateContext(janela);
    if (!gl_ctx) {
        ENG_ERROR("editor", "contexto GL falhou: %s", SDL_GetError());
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    Gl gl;
    if (!gl.init()) {
        ENG_ERROR("editor", "nao consegui carregar as funcoes de GL");
        SDL_GL_DestroyContext(gl_ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    IRenderer* renderer = create_gl_renderer();
    if (!renderer || !renderer->init(opts.width, opts.height)) {
        ENG_ERROR("editor", "backend de render indisponivel");
        SDL_GL_DestroyContext(gl_ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }

    AtlasImage atlas;
    const bool do_png = load_atlas_png("assets/atlas.png", atlas, 4, 4);
    if (!do_png) atlas = make_demo_atlas(4, 4, 32);
    renderer->create_texture(atlas.width, atlas.height, atlas.rgba.data());

    float editor_camera_fov = 60.0f;
    float editor_camera_aspecto = 0.0f;
    // Meshes do modo 3D (M4 parte 1): cubo com normal por face e plano do chão.
    const std::uint32_t mesh_cubo = renderer->create_mesh(make_cube_mesh(0.5f));
    const std::uint32_t mesh_plano = renderer->create_mesh(make_plane_mesh(4.0f, 0.0f));

    // Modelo de glTF (M4 parte 3): TODOS os meshes e primitivas, com a cor do arquivo,
    // a câmera (perspectiva) e a luz direcional quando o arquivo trouxer.
    const GltfCena cena_gltf = load_gltf(opts.modelo);
    std::vector<Editor::ModeloParte> partes;
    std::uint32_t mesh_modelo = 0;
    if (cena_gltf.ok) {
        for (const auto& no : cena_gltf.nos) {
            for (const auto& prim : cena_gltf.meshes[no.mesh].primitivas) {
                const std::uint32_t id = renderer->create_mesh(prim.mesh);
                if (id == 0) continue;
                if (mesh_modelo == 0) mesh_modelo = id;
                TextureId tex = kTextureDefault;
                if (!prim.imagem.empty()) {
                    Image img;
                    if (decode_image(prim.imagem.data(), prim.imagem.size(), img)) {
                        tex = renderer->create_texture(img.width, img.height, img.rgba.data());
                        ENG_INFO("editor", "textura do material '%s': %dx%d (textura %u)",
                                 prim.material.c_str(), img.width, img.height, tex);
                    } else {
                        ENG_ERROR("editor", "textura '%s' nao decodificou", prim.imagem_uri.c_str());
                    }
                }
                // Material PBR: decodifica as imagens do arquivo e cria no renderer.
                std::uint32_t mat_id = 0;
                if (prim.mat_index >= 0 &&
                    prim.mat_index < static_cast<int>(cena_gltf.materiais.size())) {
                    const GltfMaterial& gm = cena_gltf.materiais[static_cast<std::size_t>(
                        prim.mat_index)];
                    if (gm.pbr()) {
                        IRenderer::MaterialDesc md;
                        md.base = gm.base;
                        md.metallic = gm.metallic;
                        md.roughness = gm.roughness;
                        md.emissivo = gm.emissivo;
                        md.normal_scale = gm.normal_scale;
                        auto decodificar = [&](const std::vector<std::uint8_t>& bytes, auto& dst,
                                               int& w, int& h) {
                            if (bytes.empty()) return;
                            Image im;
                            if (decode_image(bytes.data(), bytes.size(), im)) {
                                dst = im.rgba;
                                w = im.width;
                                h = im.height;
                            }
                        };
                        decodificar(gm.base_img, md.base_rgba, md.base_w, md.base_h);
                        decodificar(gm.mr_img, md.mr_rgba, md.mr_w, md.mr_h);
                        decodificar(gm.normal_img, md.normal_rgba, md.normal_w, md.normal_h);
                        decodificar(gm.emissivo_img, md.emissivo_rgba, md.emissivo_w,
                                    md.emissivo_h);
                        mat_id = renderer->create_material(md);
                        ENG_INFO("editor", "material PBR '%s': metal %.2f rough %.2f "
                                 "normal %s", gm.nome.c_str(), gm.metallic, gm.roughness,
                                 gm.normal_img.empty() ? "nao" : "sim");
                    }
                }
                partes.push_back(Editor::ModeloParte{id, prim.cor, no.mundo, tex, mat_id});
            }
        }
        if (cena_gltf.camera.presente) {
            editor_camera_fov = cena_gltf.camera.yfov_deg;
            editor_camera_aspecto = cena_gltf.camera.aspecto;
        }
        if (cena_gltf.luz.presente) {
            renderer->set_light(cena_gltf.luz.direcao, cena_gltf.luz.cor);
            ENG_INFO("editor", "luz do arquivo: cor %.2f/%.2f/%.2f, direcao %.2f/%.2f/%.2f, "
                     "intensidade %.2f", cena_gltf.luz.cor.r, cena_gltf.luz.cor.g,
                     cena_gltf.luz.cor.b, cena_gltf.luz.direcao.x, cena_gltf.luz.direcao.y,
                     cena_gltf.luz.direcao.z, cena_gltf.luz.intensidade);
        }
        ENG_INFO("editor", "glTF: %zu meshes, %d primitivas, %zu vertices, %zu partes | camera %s%s",
                 cena_gltf.meshes.size(), cena_gltf.primitivas_total, cena_gltf.vertices_total(),
                 partes.size(), cena_gltf.camera.presente ? "do arquivo (fov)" : "padrao",
                 cena_gltf.avisos.empty() ? "" : (", " + cena_gltf.avisos).c_str());
    } else {
        ENG_WARN("editor", "glTF nao carregou: %s", cena_gltf.erro.c_str());
    }

    const float exposicao = opts.exposicao;
    renderer->set_ambiente(0.03f);
    Editor editor;
    editor.set_atlas(atlas);
    editor.set_meshes(mesh_cubo, mesh_plano);
    editor.set_modelo(partes);
    editor.set_camera_arquivo(cena_gltf.camera.presente, editor_camera_fov, editor_camera_aspecto);
    editor.carregar_boneco(*renderer, "assets/models/boneco-skin.gltf");
    editor.load_or_default(opts.scene_path);
    FileWatcher asset_watch;
    asset_watch.set_path("assets/atlas.png");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = opts.probe ? nullptr : "assets/editor_layout.ini";
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForOpenGL(janela, gl_ctx);
    ImGui_ImplOpenGL3_Init("#version 460");
    ENG_INFO("editor", "ImGui %s | docking %s | cena %s (%zu entidades)",
             IMGUI_VERSION, (io.ConfigFlags & ImGuiConfigFlags_DockingEnable) ? "ligado" : "off",
             opts.scene_path.c_str(), editor.scene().count());

    if (opts.start_play) editor.start_play();
    if (opts.view_3d) editor.set_view_3d(true);

    int frames = 0;
    long long cobertura = -1;
    bool probe_reprovado = false;
    int w_px = opts.width;
    int h_px = opts.height;
    double ms_mundo = 0.0, ms_mundo_max = 0.0, ms_blit = 0.0, ms_frame = 0.0;
    double tempo_3d = 0.0;
    double tempo_boneco = 0.0;  // relogio do personagem (real no interativo)
    long long n_medido = 0;
    double ultimo = SDL_GetTicks() / 1000.0;
    bool rodando = true;
    while (rodando) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) rodando = false;
            if (ev.type == SDL_EVENT_KEY_DOWN) {
                const bool ctrl = (ev.key.mod & SDL_KMOD_CTRL) != 0;
                if (ev.key.key == SDLK_ESCAPE) rodando = false;
                if (ev.key.key == SDLK_F5) g_toggle_play = true;
                if (ev.key.key == SDLK_S && ctrl) g_salvar_pedido = true;
                if (ev.key.key == SDLK_N && ctrl) g_novo_pedido = true;
                if (ev.key.key == SDLK_Z && ctrl) {
                    if ((ev.key.mod & SDL_KMOD_SHIFT) != 0) {
                        g_redo_pedido = true;
                    } else {
                        g_undo_pedido = true;
                    }
                }
                if (ev.key.key == SDLK_Y && ctrl) g_redo_pedido = true;
                if (ev.key.key == SDLK_1) editor.set_gizmo_mode(GizmoMode::Translate);
                if (ev.key.key == SDLK_2) editor.set_gizmo_mode(GizmoMode::Rotate);
                if (ev.key.key == SDLK_3) editor.set_gizmo_mode(GizmoMode::Scale);
                if (ev.key.key == SDLK_DELETE) g_apagar_pedido = true;
                if (ev.key.key == SDLK_4) editor.toggle_view_3d();
            }
        }

        const double agora = SDL_GetTicks() / 1000.0;
        const double dt = agora - ultimo;
        ultimo = agora;

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(janela, &w, &h);
        w_px = w;
        h_px = h;
        const double t_frame = eng::now_ms();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(),
                                     ImGuiDockNodeFlags_PassthruCentralNode);
        barra_de_menu(editor);
        barra_de_status(editor);
        painel_hierarquia(editor);
        painel_inspetor(editor);
        painel_jogo(editor);

        if (g_toggle_play) {
            g_toggle_play = false;
            if (editor.playing()) {
                editor.stop_play();
            } else {
                editor.start_play();
            }
        }
        if (g_novo_pedido) {
            g_novo_pedido = false;
            editor.new_scene();
        }
        if (g_salvar_pedido) {
            g_salvar_pedido = false;
            editor.save(nullptr);
        }
        if (g_undo_pedido) {
            g_undo_pedido = false;
            editor.undo();
        }

        // Gizmo (só em edição): clique pega a entidade, arrasto move com grid snap,
        // soltar fecha o movimento (e grava um passo de undo).
        if (!editor.playing() && g_hover_jogo) {
            const ImVec2 mp = ImGui::GetIO().MousePos;
            const float esc_mouse = ImGui::GetMainViewport()->Size.x > 1.0f
                                        ? static_cast<float>(w_px) / ImGui::GetMainViewport()->Size.x
                                        : 1.0f;
            float wx = 0.0f, wy = 0.0f;
            int bx = 0, by = 0, bw = 0, bh = 0;
            renderer->blit_rect(bx, by, bw, bh);
            Vec2 mundo;
            if (painel_para_mundo(bx, by, bw, bh, kGameW, kGameH, h_px, esc_mouse, mp.x, mp.y,
                                  editor.camera(), mundo)) {
                wx = mundo.x;
                wy = mundo.y;
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    const EntityId atingida = editor.pick(wx, wy);
                    const bool shift = ImGui::GetIO().KeyShift;
                    if (atingida != kNoEntity && shift) {
                        editor.toggle_select(atingida);  // shift+clique soma/retira
                    } else if (atingida != kNoEntity) {
                        editor.begin_drag(atingida, wx, wy);
                    } else if (!shift) {
                        editor.select(kNoEntity);
                    }
                }
                if (editor.dragging() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    editor.update_drag(wx, wy, kGridSnap);
                }
            }
            if (editor.dragging() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                editor.end_drag();
            }
        }
        if (g_redo_pedido) {
            g_redo_pedido = false;
            editor.redo();
        }
        if (g_apagar_pedido) {
            g_apagar_pedido = false;
            editor.delete_selecionadas();
        }

        ImGui::Render();

        // 1) fundo do frame inteiro (quase preto: é a cor das barras do letterbox)
        gl.viewport(0, 0, w, h);
        gl.clear_color(kBarColor.r, kBarColor.g, kBarColor.b, 1.0f);  // cor das barras
        gl.clear(kGL_COLOR_BUFFER_BIT);

        // 2) mundo (cena ou Pong) num FBO de resolução própria e blit no painel
        if (g_painel_jogo.valido()) {
            // O ImGui trabalha em points; glViewport/glScissor em pixels. Com escala != 1
            // (alto DPI) o retângulo precisa ser multiplicado, senão o mundo sai deslocado.
            const float esc = ImGui::GetMainViewport()->Size.x > 1.0f
                                  ? static_cast<float>(w) / ImGui::GetMainViewport()->Size.x
                                  : 1.0f;
            const int px = static_cast<int>(g_painel_jogo.x * esc);
            const int pw = static_cast<int>(g_painel_jogo.w * esc);
            const int ph = static_cast<int>(g_painel_jogo.h * esc);
            const int py = h - static_cast<int>(g_painel_jogo.y * esc) - ph;  // GL: y para cima
            // Relogio do boneco ANTES do desenho (antes ficava depois do draw_world, entao a
            // animacao nunca saia do frame zero). No modo automatico o tempo e virtual
            // (frames/60) para a captura ser reproduzivel; no interativo e tempo real.
            editor.set_boneco_tempo(static_cast<float>(opts.frames > 0 ? frames / 60.0
                                                                      : tempo_boneco));
            const double t_mundo = eng::now_ms();
            if (renderer->begin_target(kGameW, kGameH)) {
                editor.draw_world(*renderer, static_cast<float>(kGameW),
                                  static_cast<float>(kGameH));
                renderer->end_target();
            }
            const double t_blit = eng::now_ms();
            // Apresentação: exposição + tone mapping + gama antes de ir para a janela.
            renderer->apresentar(exposicao);
            renderer->blit_target(px, py, pw, ph);
            const double t_fim = eng::now_ms();
            const double d_mundo = t_blit - t_mundo;
            const double d_blit = t_fim - t_blit;
            ms_mundo += d_mundo;
            if (d_mundo > ms_mundo_max) ms_mundo_max = d_mundo;
            ms_blit += d_blit;
            ++n_medido;
            gl.viewport(0, 0, w, h);

            if (opts.probe && (opts.frames <= 0 || frames == opts.frames - 1)) {
                // A sonda mede DUAS coisas: a caixa do blit (retângulo) e os pixels de
                // sprite (que saíram do clear do jogo). Só a segunda prova desenho.
                const ProbeResult pr = medir_caixa(*renderer, px, py, pw, ph);
                if (pr.leu) {
                    cobertura = pr.sprites;
                    int brx = 0, bry = 0, brw = 0, brh = 0;
                    renderer->blit_rect(brx, bry, brw, brh);
                    ENG_INFO("editor",
                             "janela %dx%d | painel %dx%d | caixa %dx%d (proporcao %.4f; alvo "
                             "16:9 = 1.7778) | barras %d px | SPRITES %lld px (%.2f%% da caixa) | "
                             "blit %dx%d em (%d,%d)",
                             w, h, pw, ph, pr.largura(), pr.altura(), pr.razao(),
                             (ph - pr.altura()) / 2, pr.sprites, pr.fracao_sprites() * 100.0,
                             brw, brh, brx, bry);
                    ENG_INFO("editor", "alvo do jogo: %dx%d (resolucao propria do FBO)", kGameW,
                             kGameH);
                    if (!pr.tem_sprite()) {
                        ENG_ERROR("editor",
                                  "probe REPROVADO: a caixa do blit tem %lld px mas nenhum "
                                  "sprite foi desenhado (contar caixa nao prova desenho)",
                                  pr.caixa);
                        probe_reprovado = true;
                    }
                }
            }
        }

        // 3) ImGui por cima
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // Captura do viewport 3D apresentado (tone mapping + gama), sem os painéis do ImGui.
        if (!opts.screenshot.empty() && opts.frames > 0 && frames == opts.frames - 1) {
            capturar_png(*renderer, kGameW, kGameH, opts.screenshot);
            ENG_INFO("editor", "captura gravada em %s (%dx%d, pos tone map)", opts.screenshot.c_str(),
                     kGameW, kGameH);
        }
        SDL_GL_SwapWindow(janela);

        tempo_3d += dt > 0.0 && dt < 0.25 ? dt : 1.0 / 60.0;
        editor.set_3d_time(static_cast<float>(tempo_3d));
        tempo_boneco += dt > 0.0 && dt < 0.25 ? dt : 1.0 / 60.0;
        if (editor.playing()) {
            // Teclado de verdade para a raquete (quando o autoplay está desmarcado).
            const bool* teclas = SDL_GetKeyboardState(nullptr);
            const float eixo = ((teclas[SDL_SCANCODE_W] || teclas[SDL_SCANCODE_UP]) ? 1.0f : 0.0f) -
                               ((teclas[SDL_SCANCODE_S] || teclas[SDL_SCANCODE_DOWN]) ? 1.0f : 0.0f);
            editor.tick(dt > 0.0 && dt < 0.25 ? static_cast<float>(dt) : 1.0f / 60.0f, eixo);
            if (opts.play_ticks > 0 && editor.pong().ticks() >= opts.play_ticks) {
                editor.stop_play();
                ENG_INFO("editor", "play parou no tick %lld (limite %d)", editor.pong().ticks(),
                         opts.play_ticks);
            }
        }

        if (frames % 20 == 0 && !editor.playing()) {
            editor.poll_reload();
            // Hot reload de ASSET: o PNG do atlas mudou no disco -> sobe outra textura.
            if (asset_watch.mudou()) {
                AtlasImage novo;
                if (load_atlas_png("assets/atlas.png", novo, 4, 4)) {
                    const TextureId tex =
                        renderer->create_texture(novo.width, novo.height, novo.rgba.data());
                    editor.set_atlas(novo, tex);
                    editor.set_status("atlas recarregado do disco (hot reload de asset)");
                    ENG_INFO("editor", "hot reload de asset: atlas %dx%d, textura %u",
                             novo.width, novo.height, tex);
                } else {
                    ENG_WARN("editor", "atlas novo nao carregou; mantendo o anterior");
                    editor.set_status("hot reload do atlas falhou (mantive o anterior)");
                }
            }
        }
        ms_frame += eng::now_ms() - t_frame;
        ++frames;
        if (opts.frames > 0 && frames >= opts.frames) rodando = false;
    }

    if (opts.save_and_exit) {
        std::string err;
        if (!editor.save(&err)) ENG_ERROR("editor", "salvar no fim falhou: %s", err.c_str());
    }

    ENG_INFO("editor",
             "fim: %d frames | %zu entidades | play %s | %lld ticks de jogo | placar %d x %d | "
             "SPRITES %lld px | %d chamadas no ultimo frame | mundo %.3f ms (max %.3f) | "
             "blit %.3f ms | frame %.3f ms | %lld amostras",
             frames, editor.scene().count(), editor.playing() ? "ligado" : "parado",
             editor.pong().ticks(), editor.pong().score_player(), editor.pong().score_ai(),
             cobertura, renderer->stats().draw_calls,
             n_medido ? ms_mundo / static_cast<double>(n_medido) : 0.0, ms_mundo_max,
             n_medido ? ms_blit / static_cast<double>(n_medido) : 0.0,
             frames ? ms_frame / static_cast<double>(frames) : 0.0, n_medido);
    std::printf("editor: %zu entidades | cena %s | placar %d x %d | frames %d\n",
                editor.scene().count(), editor.scene_path.c_str(), editor.pong().score_player(),
                editor.pong().score_ai(), frames);

    if (opts.probe && probe_reprovado) {
        ENG_ERROR("editor", "saindo com 1: o probe nao achou sprite");
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        renderer->shutdown();
        delete renderer;
        SDL_GL_DestroyContext(gl_ctx);
        SDL_DestroyWindow(janela);
        SDL_Quit();
        return 1;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    renderer->shutdown();
    delete renderer;
    SDL_GL_DestroyContext(gl_ctx);
    SDL_DestroyWindow(janela);
    SDL_Quit();
    return 0;
}

}  // namespace eng
