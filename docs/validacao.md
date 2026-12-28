# Como verificar a experiência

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

## No Quest 3

1. Conecte o headset ao PC pelo Virtual Desktop e execute `Verificar-OpenXR.cmd`. Anote qual runtime aparece. Confirme suporte a Direct3D 11, posição e orientação.
2. Abra `Jogar-VR.cmd` com a Steam aberta. Olhando para a frente, pressione X. Incline a cabeça devagar para os lados. O chão deve permanecer estável e as ferramentas devem acompanhar os controles.
3. Aponte o laser para a pedra clara à direita. Segure o gatilho, mova a mão lateralmente e solte. Confira se a posição do corte coincide com a linha nas duas vistas.
4. Use o gancho na metade superior e recue a mão. Faça um teste com B para prender o foguete e outro toque prolongado para ativá-lo. Verifique também o retorno háptico.
5. Experimente o giro pelo analógico, a caminhada e o retorno ao checkpoint. Confira o áudio ao virar a cabeça. Use Y por 1,6 segundo para sair.

Ainda precisam de validação física a escala percebida, o conforto, a ergonomia, a latência, a qualidade do áudio e o desempenho sustentado no Quest. Em caso de falha, o arquivo mais útil é `local/runtime/TinyVR.log`. Os registros gerais da Steam e do jogo podem conter dados pessoais e ficam locais.
