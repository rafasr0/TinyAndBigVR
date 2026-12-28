# TinyAndBigVR

Protótipo de mod PCVR em primeira pessoa para **Tiny and Big: Grandpa's Leftovers**. Três áreas de teste usam a versão Steam de 64 bits para Windows, build 514136. A simulação do jogo roda uma vez por quadro e a câmera desenha duas vistas com a pose e o campo de visão de cada olho. As ferramentas são modelos originais do mod.

O jogo real já foi testado com poses simuladas de cabeça e controles, inclusive cortes, gancho, foguete, caminhada e salto. A experiência física no Quest 3 via Virtual Desktop ainda precisa de validação. O protótipo requer um PC com GPU NVIDIA e suporte a WGL_NV_DX_interop2.

## Uso neste PC

1. Deixe a Steam aberta com o jogo instalado e feche outra sessão do jogo antes de iniciar o mod.
2. Conecte o Quest 3 pelo Virtual Desktop. Abra **Verificar-OpenXR.cmd** para ver qual runtime está ativo e se há um headset pronto.
3. Abra um dos atalhos abaixo. Mantenha a cabeça voltada para a frente ao entrar na fase. O botão X recentraliza a visão.

| Atalho | Área |
| --- | --- |
| Jogar-VR.cmd | Penhasco (01bcliff), com uma pedra clara à direita para praticar o corte |
| Ponte-VR.cmd | Ponte (02bridge), com vista aberta do desfiladeiro e da pirâmide |
| Piramide-VR.cmd | Entrada da pirâmide (04pyramid) |

O mod usa o runtime OpenXR ativo no Windows com Direct3D 11. O Virtual Desktop é a conexão com o PC. O nome do runtime aparece ao abrir **Verificar-OpenXR.cmd**, sem precisar escolher VDXR ou SteamVR no mod. O script preserva a configuração atual. A compatibilidade de cada runtime com esta versão ainda depende de teste no headset.

- Se aparecer `Nenhum runtime OpenXR disponivel`, conecte o Quest no Virtual Desktop e confira a opção de OpenXR no Streamer. Se já usa SteamVR, abra-o antes de repetir a verificação.
- Se o nome do runtime aparecer junto de `Sem headset pronto`, confira se a sessão do headset está conectada ao PC.
- Se aparecer `OpenXR com suporte a 6DoF detectado`, experimente a ponte para observar a escala ou o penhasco para testar as ferramentas.

Para uma demonstração automática no monitor, use **Previa.cmd** com a Steam aberta. Essa prévia usa um runtime de teste apenas no processo iniciado e termina sozinha. Uma gravação em MP4, quando disponível em `evidence`, pode ser vista sem iniciar o jogo.

## Controles Touch

| Controle | Ação |
| --- | --- |
| Analógico esquerdo | Andar na direção da cabeça ou para os lados |
| Analógico direito | Girar em passos de 30 graus |
| A | Pular |
| X | Recentralizar |
| Gatilho direito | Apontar, segurar para fixar o ponto de corte, mover a mão e soltar para cortar |
| Gatilho esquerdo | Segurar até o gancho prender. Recuar a mão para puxar ou andar para trás |
| B | Tocar para fixar o foguete. Quando ele chegar, apertar de novo e segurar para dar empuxo |
| Empunhadura direita + gatilho direito | Alternativa ao botão B |
| Pressionar os dois analógicos por 0,7 s | Voltar ao checkpoint |
| Y por 1,6 s | Encerrar |

O laser mantém o primeiro ponto escolhido. Olhar para outro lado não muda o gesto de corte. Há uma ferramenta ativa de cada vez. O indicador no objeto mostra a interseção com a geometria e o jogo decide o que pode ser afetado. A corda usa o ponto fixado pelo jogo. Para puxar pelo analógico, recue até a corda ficar esticada. A puxada física adiciona força apenas ao corpo móvel conectado, com limites de distância, massa e velocidade.

## Escopo e dados

O projeto prepara uma cópia em `local/runtime` usando a instalação do próprio jogador. Um verificador de versão bloqueia executáveis incompatíveis. A cópia do executável seleciona a persistência local, mantém inativa a publicação de estatísticas e conquistas do perfil de prática e usa o módulo de controle do mod. As bibliotecas da Steam permanecem intactas. A execução usa o cliente, a licença e o aplicativo da Steam e pode contar como tempo de jogo.

O log da cópia deve indicar `Steam Cloud disabled`. Os avisos `Couldn't update stat on Steam` e `Couldn't unlock achievement on Steam` são esperados, pois o jogo segue o caminho em que o envio está desativado. O iniciador compara os arquivos de save do aplicativo antes e depois de cada execução e verifica se o jogo registrou envios. As versões iniciais de desenvolvimento ainda permitiam contadores externos. Use a versão atual de `main`.

O repositório contém só o código do projeto e a documentação. A cópia, o perfil local, as dependências e as gravações ficam fora do Git. A posição e a orientação do ouvinte do OpenAL seguem a cabeça quando há um contexto de áudio disponível. As áreas de teste omitem a abertura cinematográfica e a interface plana. O texto dos efeitos de quadrinhos diminui perto da câmera para preservar a visão das ferramentas. Campanha completa, menus em VR e outros níveis ainda estão fora desta versão.

## Compilar em outro PC

Requer Python 3.12, LLVM-MinGW x64 com `clang`, `clang++` e `llvm-ar` no PATH, Windows e a build indicada. O script baixa Lua 5.1.5 e o carregador OpenXR da Khronos na pasta local e verifica os hashes. A instalação é procurada nas bibliotecas padrão deste projeto. Para outro local, defina `TINYVR_GAME` com a pasta que contém `assets` e `bin64`.

```powershell
python scripts/build.py --lab
python scripts/run.py --lab --scene tour --frames 1440 --validation
python tests/verify.py
python scripts/run.py --check
```

O [roteiro de validação](docs/validacao.md) explica os 15 cenários, a gravação local e a conferência no headset.

Após editar C++, rode novamente o primeiro comando ou passe `--build` ao iniciador. Os testes guardam imagens e relatórios em `evidence`. O log do mod fica em `local/runtime/TinyVR.log`.

Para ajustar a escala e o giro, use por exemplo `python scripts/run.py --scale 0.64 --height 0.35 --turn 30 --size 2048`. A escala é expressa em unidades de jogo por metro e afeta cabeça, distância interpupilar e mãos igualmente. Reduzi-la faz o mundo parecer maior. A altura é o deslocamento vertical dos olhos em relação à origem do personagem. O tamanho é o lado da imagem interna em pixels antes do recorte por olho.

Projeto independente, sem vínculo com os estúdios do jogo ou os fabricantes de hardware.
