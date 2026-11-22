#pragma once
// Runtime de um modelo glTF com skin e animação: avalia a animação num instante, compõe a
// matriz do mundo de cada nó e deforma o mesh na CPU (até 4 influências por vértice).
//
// CPU e não GPU: o mesh é pequeno, e assim a deformação é exatamente o que o teste compara
// com a conta à mão. GPU skinning fica como otimização declarada.
#include <string>
#include <vector>

#include "render/gltf.h"
#include "render/mesh.h"

namespace eng {

class ModeloAnimado {
public:
    bool carregar(const std::string& caminho);
    bool ok() const { return ok_; }
    const std::string& erro() const { return erro_; }

    // Aplica a animação `indice` no tempo t (segundos, com loop) e recomputa as matrizes.
    void avaliar(float t);

    int nos() const { return static_cast<int>(nos_.size()); }
    Mat4 mundo(int no) const {
        return no >= 0 && no < static_cast<int>(nos_.size()) ? mundo_[static_cast<std::size_t>(no)]
                                                             : Mat4(1.0f);
    }
    float duracao() const;
    const std::string& nome_animacao() const { return nome_animacao_; }
    int animacoes() const { return static_cast<int>(animacoes_.size()); }
    int skins() const { return static_cast<int>(skins_.size()); }

    // Mesh deformado da primitiva (cópia quando não há skin).
    // `no_da_malha` é o nó que carrega o mesh: entram a matriz dele na conta do skin.
    MeshData deformar(const GltfPrimitiva& primitiva, int skin, int no_da_malha = -1) const;

    // Nós que têm mesh (para o jogo desenhar), com o skin de cada um.
    struct NoDesenho {
        int no = -1;
        int mesh = -1;
        int skin = -1;
    };
    std::vector<NoDesenho> nos_com_mesh() const;

private:
    void recompor();

    bool ok_ = false;
    std::string erro_;
    std::vector<GltfNoBase> nos_;
    std::vector<Mat4> locais_;
    std::vector<Mat4> mundo_;
    std::vector<GltfSkin> skins_;
    std::vector<GltfAnimacao> animacoes_;
    std::vector<int> raizes_;
    std::string nome_animacao_;
};

}  // namespace eng
