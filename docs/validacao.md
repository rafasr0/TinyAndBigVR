# Como verificar a experiência

## Sem Steam, jogo ou headset

O comando `python tests/test_isolation.py` cria dados fictícios em diretórios temporários e executa 31 verificações do iniciador. Ele cobre duas sessões simultâneas, arquivos compartilhados, pastas redirecionadas, falhas na verificação dos saves, interrupção do processo filho e separação do perfil de simulação. Há verificações para o primeiro uso, quando a sessão VR ainda não criou um save local, e para o comportamento da sala de diagnóstico sem um runtime ativo.

O comando `python tests/test_device.py` compila o projeto e executa os testes de matemática e de botões. Em seguida abre uma janela OpenGL oculta com a mesma sala de `Testar-Quest.cmd`. O runtime simulado fica restrito ao processo de teste. Esta etapa requer a GPU NVIDIA e as dependências de compilação, mas dispensa a instalação do jogo.

| Cenário | Verificação na saída da GPU |
| --- | --- |
| still e linear | Compara os mesmos pixels nos dois olhos em RGBA sRGB e BGRA linear. Verifica as cores de meios-tons e a ordem dos canais. |
| tracking | Calcula a projeção de um detalhe do cortador para os dois olhos com movimento da cabeça, campo de visão assimétrico e texturas retangulares. |
| loss | Verifica a perda de pose de uma mão, seis quadros sem imagem, a troca de foco e a ausência de um segundo disparo com o gatilho mantido. |
| device | Confere o perfil Touch Plus em cada mão, o alinhamento dos alvos, as marcas da régua de um metro, a mão e a duração de três pedidos de vibração e uma espera de textura repetida. Uma mudança em STAGE é ignorada. As alterações em LOCAL entram nos quadros 14 e 21. A segunda inclui uma transformação conhecida, então as imagens antes e depois devem coincidir. A cabeça se desloca no final para confirmar que a visão segue respondendo. |

Os relatórios e capturas ficam em `evidence/quest`. O arquivo `TinyVR.log` indica se a sessão foi simulada. O simulador também produz `runtime.log` e as imagens selecionadas. O nome de um perfil sugerido em `Bindings` indica que o runtime aceitou a sugestão. A linha `Active profile` mostra a escolha comunicada para aquela mão.

## Com o jogo instalado e sem headset

Rode `python tests/verify.py` no diretório do projeto. A bateria compila o módulo do mod, o diagnóstico e o runtime de testes. Cada cenário abre o jogo silenciosamente na cópia, com a Steam em execução. É possível escolher um caso com `--case tug` ou combinar vários argumentos `--case`. O runtime de teste é habilitado somente nos processos iniciados para a simulação. Nenhum arquivo do jogo precisa ser enviado ao GitHub.

| Cenário | O que o teste exige |
| --- | --- |
| still | Um detalhe do cortador aparece nas coordenadas previstas de cada olho, com a paralaxe esperada para 64 mm. |
| tracking | O mesmo detalhe acompanha a cabeça em movimento, com lentes assimétricas e texturas BGRA retangulares. Havendo contexto de som, a orientação do OpenAL também acompanha a cabeça. |
| loss | Seis quadros sem imagem válida não entregam projeções. A volta do controle não repete o disparo. |
| cut e vertical | A linha cobre os dois lados da mira, o motor entra nos estados de mira e corte e a pedra dá lugar a duas peças separadas no eixo esperado. |
| rope | Uma caminhada para trás tensiona a corda e move a pedra. |
| tug | Recuar a mão esquerda move o objeto sem deslocar o corpo do jogador. |
| rocket | O primeiro toque fixa o foguete. O segundo aciona o empuxo e move o objeto. As letras de impacto não devem bloquear a ferramenta em nenhum dos olhos. |
| walk e turn | O personagem caminha, anda de lado, salta e respeita a direção de um giro de 30 graus. |
| reset e fall | A câmera volta ao checkpoint pelo atalho e após uma queda. |
| bridge e pyramid | As outras áreas abrem, o personagem se desloca e consegue pular. |
| quit | Segurar Y encerra a sessão sem precisar de teclado. |

Os testes usam o carregador OpenXR, a camada de validação da Khronos, o OpenGL do jogo e texturas Direct3D 11 reais. Cada diretório de execução em `evidence` guarda os relatórios e os quadros selecionados. A cadência de entrada é simulada. O roteiro também verifica a assinatura do executável de prática e rejeita uma origem incompatível. Nenhum tempo medido aqui inclui compressão, rede, decodificação ou o compositor de um Quest.

O comando `python tests/record.py` grava uma amostra local em MP4 a partir do olho esquerdo, sem áudio, usando FFmpeg e ffprobe no PATH. Requer a build de testes e espaço temporário para cerca de 5 GB em 1440 pixels. O vídeo é uma captura do jogo em execução com poses programadas. Na pirâmide, os três primeiros quadros ficam fora da gravação enquanto o céu carrega. A reprodução em uma tela plana não testa a percepção de profundidade no headset.

## Save de prática

O save da sessão VR fica em `local/runtime/default.save`. Durante uma simulação com o jogo, o iniciador reserva esse arquivo em `local/practice.pending` e usa o espaço para `local/profile/simulation.save`. Ao sair, os dois arquivos retornam aos respectivos locais, inclusive se o processo do jogo falhar.

Se o iniciador for encerrado à força durante esse intervalo, a próxima execução avisa que encontrou `local/practice.pending` e para antes de abrir o jogo. Primeiro confira se o jogo e a prévia fecharam. Preserve uma cópia dos três arquivos que existirem. O arquivo pendente é o save de prática. Separe o `default.save` deixado pela simulação antes de devolver `practice.pending` ao nome `local/runtime/default.save`. Se o aviso mencionar `local/simulation.pending`, a sessão começou sem um save de prática. Nesse caso, separe o `default.save` da simulação e guarde o marcador fora de `local` antes de voltar a jogar. Esse marcador é um arquivo vazio. Todo o procedimento é restrito à cópia do mod e preserva os arquivos da Steam.

## No Quest 3

1. Conecte o headset ao PC pelo Virtual Desktop e execute `Testar-Quest.cmd`. Leia o nome do runtime na janela. A régua tem 1 m virtual e os olhos começam a 1,60 m do piso virtual. A sala usa a posição inicial como referência, sem medir a altura física da pessoa. Aponte para os alvos, teste os dois gatilhos e o botão B e observe se a régua fica parada ao inclinar a cabeça. A confirmação de comando e a vibração são verificações distintas. Saia com Y por 1,6 segundo ou Esc no teclado.
2. Abra `Jogar-VR.cmd` com a Steam aberta. Olhando para a frente, pressione X. Incline a cabeça devagar para os lados. O chão deve permanecer estável e as ferramentas devem acompanhar os controles.
3. Aponte o laser para a pedra clara à direita. Segure o gatilho, mova a mão lateralmente e solte. Confira se a posição do corte coincide com a linha nas duas vistas.
4. Use o gancho na metade superior e recue a mão. Faça um teste com B para prender o foguete e outro toque prolongado para ativá-lo. Verifique também o retorno háptico.
5. Experimente o giro pelo analógico, a caminhada e o retorno ao checkpoint. Confira o áudio ao virar a cabeça. Use Y por 1,6 segundo para sair.

Ainda precisam de validação física a escala percebida, o conforto, a ergonomia, a latência, a qualidade do áudio e o desempenho sustentado no Quest. Em caso de falha, o arquivo mais útil é `local/runtime/TinyVR.log`. Os registros gerais da Steam e do jogo podem conter dados pessoais e ficam locais.
