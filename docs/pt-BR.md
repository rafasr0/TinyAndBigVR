# TinyAndBigVR

[English](../README.md) · **Português (Brasil)**

**Prévia experimental em código-fonte.** É preciso [compilar o projeto](#compilar-no-windows) antes de usar os atalhos. Os testes de VR até agora usaram rastreamento simulado. O teste com um headset físico continua pendente.

Protótipo de mod PCVR em primeira pessoa para **Tiny and Big: Grandpa's Leftovers**. O seletor em VR cobre as seis fases da campanha, os sete desafios retrô, a abertura e o epílogo da versão Steam de 64 bits para Windows, build 514136. A simulação do jogo roda uma vez por quadro e a câmera desenha duas vistas com a pose e o campo de visão de cada olho. As ferramentas são modelos originais do mod.

Os testes com o jogo instalado usam poses simuladas de cabeça e controles. Cobrem menus, entradas e saídas de fase, legendas, créditos, cortes, gancho, foguete, caminhada, salto, teleporte e ajustes de conforto. Os testes de transição acionam eventos de saída e deixam a resolução dos desafios e o combate completo para uma partida jogada. A experiência física no Quest 3 via Virtual Desktop ainda precisa de validação. O protótipo requer um PC com GPU NVIDIA e suporte a WGL_NV_DX_interop2.

## Primeira partida

1. Conecte o Quest 3 ao PC pelo Virtual Desktop e abra **Testar-Quest.cmd**. O atalho identifica o runtime OpenXR e abre uma sala de teste sem iniciar Tiny and Big nem acessar os saves. Para só consultar a conexão, use **Verificar-OpenXR.cmd**.
2. Na sala, incline a cabeça de lado e confira se a régua de um metro e os alvos permanecem no lugar. Experimente os dois gatilhos e B, um por vez. O painel confirma os três comandos. Mantenha Y por 1,6 segundo ou pressione Esc no teclado para sair do teste.
3. Para jogar, entre na sua conta da Steam, feche outras sessões de Tiny and Big e abra **Jogar-VR.cmd**. Olhe para a frente. Aponte para uma opção e aperte o gatilho de qualquer mão. Também pode usar o analógico esquerdo e A. Pressione X para trazer o painel à sua frente.

| Atalho | Área |
| --- | --- |
| Jogar-VR.cmd | Menu inicial em VR, com o jogo em pausa |
| Penhasco-VR.cmd | Penhasco (01bcliff), com uma pedra clara à direita para praticar o corte |
| Ponte-VR.cmd | Ponte (02bridge), com vista aberta do desfiladeiro e da pirâmide |
| Piramide-VR.cmd | Entrada da pirâmide (04pyramid) |

O mod usa o runtime OpenXR ativo no Windows com Direct3D 11. O Virtual Desktop é a conexão com o PC. O nome do runtime aparece ao abrir **Verificar-OpenXR.cmd**, sem precisar escolher VDXR ou SteamVR no mod. O script preserva a configuração atual. A compatibilidade de cada runtime com esta versão ainda depende de teste no headset.

- Se aparecer `No OpenXR runtime available` ou `Nenhum runtime OpenXR disponivel`, conecte o Quest no Virtual Desktop e confira a opção de OpenXR no Streamer. Se já usa SteamVR, abra-o antes de repetir a verificação.
- Se o nome do runtime aparecer junto de `Headset not ready` ou `Sem headset pronto`, confira se a sessão do headset está conectada ao PC.
- Se aparecer `Open Steam, sign in and try again` ou `No running Steam client detected`, abra a Steam, espere a biblioteca carregar e execute **Jogar-VR.cmd** outra vez. O iniciador verifica o cliente antes de abrir o jogo. A sala de teste funciona sem a Steam.
- Se a verificação passar, experimente a ponte para observar a escala ou o penhasco para testar as ferramentas.

A sala de teste usa a mesma renderização das ferramentas e o mesmo envio de imagens do mod. Os alvos indicam a direção da mira. A confirmação no painel registra a entrada do controle, independentemente de onde o usuário apontou. A física dos objetos pertence ao jogo. A sala fecha automaticamente após três minutos de teste e deixa um relatório em `evidence/quest`. O teste não mede a altura física do usuário.

Para uma demonstração automática no monitor, use **Previa.cmd** com a Steam aberta. Essa prévia usa um runtime de teste apenas no processo iniciado e termina sozinha. Uma gravação em MP4, quando disponível em `evidence`, pode ser vista sem iniciar o jogo.

## Menu em VR

O mod inicia em inglês. No menu inicial ou durante a pausa, abra **Settings → Language → Português (Brasil)**. A marca de seleção mostra o idioma ativo. Para voltar ao inglês, escolha **Ajustes → Idioma → English**. Use **B** para voltar uma tela ou **Y** para retomar a partida.

A troca vale na hora para menus, nomes de fases, dicas, comandos e botões das legendas. A tradução brasileira é do mod. O texto dos diálogos, as cenas e os créditos originais continuam em inglês. Ao sair normalmente pelo headset, o idioma fica salvo em `local/preferences.json` e passa a valer também nos atalhos de fase, na verificação OpenXR e na sala de teste. Restaurar os ajustes de conforto preserva o idioma. As simulações iniciam em inglês e não gravam preferências.

- **New campaign** (Nova campanha) exibe a abertura e leva ao tutorial. A mochila fica à frente. As ferramentas aparecem conforme o personagem as encontra.
- **Levels** (Fases) abre Tutorial, Penhasco, Ponte, Pirâmide, Interior ou Confronto final. **Retro challenges** (Desafios retrô) leva às sete salas de treino, cada uma com seu conjunto de ferramentas. A seleção direta começa com uma entrada curta. Para ver as introduções, ative **Settings → Level intros** (Ajustes → Aberturas).
- **Cutscenes** (Cenas) exibe a abertura ou o epílogo. A câmera do jogo se move dentro de uma tela fixa no espaço. X reposiciona a tela. As legendas usam o texto em inglês da instalação e indicam **A** quando a cena espera confirmação. O epílogo mostra as 18 páginas de créditos e volta ao menu.
- Toque em **Y** para pausar. O cenário para enquanto a cabeça e os controles continuam rastreados. No painel, **B** volta e **Y** retoma. É possível voltar ao checkpoint, recomeçar uma fase, escolher outro destino e consultar os controles. Na abertura e no epílogo, o painel oferece pular e rever a cena.
- **Settings** (Ajustes) reúne conforto, aberturas e idioma. Durante o jogo também oferece rádio e troca de música. Os ajustes de conforto, a opção de aberturas e a última fase jogada ficam em `local/preferences.json` após encerrar uma sessão de headset normalmente. **Replay last level** (Repetir última fase) recomeça a fase. Os atalhos diretos mantêm a entrada curta.

## Conforto e teleporte

No menu inicial ou na pausa, abra **Settings → Comfort** ou **Ajustes → Conforto**. Selecione uma opção para alternar os valores.

| Ajuste | Padrão | Alternativas |
| --- | --- | --- |
| Movimento | Caminhada | Teleporte |
| Vinheta | Desligada | Leve, Média ou Forte. As bordas escurecem aos poucos quando o personagem se desloca e clareiam quando ele para. Inclinar a cabeça por si só mantém a imagem livre. |
| Velocidade | Normal | Média e Lenta limitam a entrada do analógico a 75% e 50%. A velocidade do personagem depende da resposta do jogo. |
| Direção | Cabeça | Mão esquerda. A caminhada segue a direção em que o controle esquerdo aponta. |

Selecione **Movimento** até aparecer **Teleporte**. Empurre o analógico esquerdo para a frente e mantenha-o nessa posição. Mire com a mão esquerda e aperte **A** quando aparecer um círculo azul-claro. Um X vermelho indica que o caminho ou o destino está bloqueado. Solte o analógico para cancelar ou preparar o próximo passo. Fora da mira, **A** continua pulando.

O teleporte dá passos curtos em chão contínuo. O mod verifica se há apoio, inclinação adequada e espaço livre no caminho e no destino. Repete a verificação na hora de confirmar. Para saltos longos e trechos que exigem movimento contínuo, use **Caminhada + Normal**. Ainda falta conferir os eventos de cada fase em uma partida completa.

O painel também oferece giro em passos de 30°, escala de 0,64 e altura de 0,35 como padrões. Reduzir a escala faz o mundo parecer maior. **Ajustes → Restaurar padrões** restaura o conforto e as aberturas de fase e mantém o idioma.

## Controles Touch

| Controle | Ação |
| --- | --- |
| Analógico esquerdo | Caminhar ou mirar o teleporte |
| Analógico direito | Girar em passos de tamanho configurável |
| A | Pular, confirmar o teleporte ou uma opção do menu, ou avançar uma fala sinalizada |
| X | Recentralizar a posição dos olhos sem girar o mundo, ou reposicionar o menu e o telão |
| Gatilho direito | Apontar, segurar para fixar o ponto de corte, mover a mão e soltar para cortar |
| Gatilho esquerdo | Segurar até o gancho prender. Recuar a mão para puxar ou andar para trás |
| B | Tocar para fixar o foguete. Quando ele chegar, apertar de novo e segurar para dar empuxo |
| Empunhadura direita + gatilho direito | Alternativa ao botão B |
| Pressionar os dois analógicos por 0,7 s | Voltar ao checkpoint |
| Toque em Y | Pausar ou retomar |
| Y por 1,6 s | Encerrar a sessão |

Após perder o foco ou o rastreamento, solte os botões e devolva os analógicos ao centro antes de usá-los novamente. O runtime pode selecionar o perfil Touch clássico ou Touch Plus. O log registra o perfil de cada mão quando o runtime sinaliza uma mudança.

O laser mantém o primeiro ponto escolhido. Olhar para outro lado não muda o gesto de corte. Há uma ferramenta ativa de cada vez. O indicador no objeto mostra a interseção com a geometria e o jogo decide o que pode ser afetado. A corda usa o ponto fixado pelo jogo. Para puxar pelo analógico, recue até a corda ficar esticada. A puxada física adiciona força apenas ao corpo móvel conectado, com limites de distância, massa e velocidade.

## Escopo e dados

O projeto prepara uma cópia em `local/runtime` usando a instalação do próprio jogador. Um verificador de versão bloqueia executáveis incompatíveis. A cópia do executável seleciona a persistência local, mantém inativa a publicação de estatísticas e conquistas do perfil de prática e usa o módulo de controle do mod. As bibliotecas da Steam permanecem intactas. A execução usa o cliente, a licença e o aplicativo da Steam e pode contar como tempo de jogo.

A prévia e os testes com o jogo usam um save diferente do usado para jogar em VR. O iniciador preserva o save de prática durante a simulação e o recoloca ao fechar. Se o próprio iniciador for encerrado à força, veja a [recuperação da cópia de prática](validacao.md#save-de-prática).

O log da cópia deve indicar `Steam Cloud disabled`. Os avisos `Couldn't update stat on Steam` e `Couldn't unlock achievement on Steam` são esperados, pois o jogo segue o caminho em que o envio está desativado. O iniciador compara os arquivos de save do aplicativo antes e depois de cada execução e verifica se o jogo registrou envios. As versões iniciais de desenvolvimento ainda permitiam contadores externos. Use a versão atual de `main`.

O repositório contém só o código do projeto e a documentação. A cópia, o perfil local, as dependências e as gravações ficam fora do Git. A posição e a orientação do ouvinte do OpenAL seguem a cabeça quando há um contexto de áudio disponível. O painel do mod substitui a navegação da interface plana. O texto dos efeitos de quadrinhos diminui perto da câmera para preservar a visão das ferramentas. Cada fase usa a simulação original e a sessão OpenXR continua aberta durante as trocas.

## Compilar no Windows

Extraia o [código-fonte](https://github.com/rafasr0/TinyAndBigVR/archive/refs/heads/main.zip) em uma pasta gravável fora da instalação do jogo e da biblioteca Steam. Reserve cerca de 3 GB livres para a cópia de prática e as dependências. Testes com captura de imagens e vídeos precisam de mais espaço.

Use [Python 3.12](https://www.python.org/downloads/windows/) e [LLVM-MinGW para Windows x64](https://github.com/mstorsjo/llvm-mingw/releases) com `clang`, `clang++` e `llvm-ar` no PATH. O script baixa Lua 5.1.5 e o carregador OpenXR da Khronos e confere os hashes. Abra o PowerShell na pasta onde está o arquivo `README.md` e execute `python scripts/build.py` para compilar.

O iniciador procura o jogo em `D:\SteamLibrary` e na instalação padrão da Steam em Arquivos de Programas (x86). Se a biblioteca estiver em outro local, ajuste o exemplo e execute os comandos na mesma janela do PowerShell.

```powershell
$env:TINYVR_GAME = 'E:\SteamLibrary\steamapps\common\TinyAndBig'
.\Testar-Quest.cmd
.\Jogar-VR.cmd
```

## Testes opcionais

Os quatro primeiros comandos não abrem o jogo. Os testes seguintes com `--lab`, `verify.py` e `verify_campaign.py` usam a instalação e a sessão da Steam. O último comando apenas consulta o OpenXR.

```powershell
python scripts/build.py --lab
python tests/test_isolation.py
python tests/test_campaign.py
python tests/test_device.py
python scripts/run.py --lab --scene tour --frames 1440 --validation
python tests/verify.py
python tests/verify_campaign.py
python scripts/run.py --check
```

O [roteiro de validação](validacao.md) explica os testes sem Steam, os testes de física e campanha, a gravação local e a conferência no headset.

Ao atualizar os fontes, o iniciador verifica se o módulo nativo do jogo precisa ser recompilado. Para compilar manualmente, rode `python scripts/build.py` ou passe `--build` ao iniciador. Os testes guardam imagens e relatórios em `evidence`. O log do mod fica em `local/runtime/TinyVR.log`.

Para ajustar a escala e o giro em uma sessão, use `python scripts/run.py --menu --scale 0.64 --height 0.35 --turn 30 --size 2048`. A escala é expressa em unidades de jogo por metro e afeta cabeça, distância interpupilar e mãos igualmente. Reduzi-la faz o mundo parecer maior. A altura é o deslocamento vertical dos olhos em relação à origem do personagem. O tamanho é o lado da imagem interna em pixels antes do recorte por olho.

Projeto independente, sem vínculo com os estúdios do jogo ou os fabricantes de hardware.
