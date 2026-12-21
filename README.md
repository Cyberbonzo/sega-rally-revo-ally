# SEGA Rally Revo no ROG Ally

Perfil para jogar a edição europeia de PC de SEGA Rally (2007), também conhecida como SEGA Rally Revo, no Bazzite. O jogo usa Direct3D 9 via Proton e DXVK. O perfil pede tela cheia a 1920 × 1080, em 16:9, com limite de 60 FPS.

## Instalação

1. Copie o conteúdo de `program files/SEGA/SEGA Rally` do seu próprio DVD para a pasta `game` ao lado dos scripts. Confirme que `game/SEGA Rally_SSE1.exe` existe.
2. Use o GE-Proton11-19 em `~/.local/share/Steam/compatibilitytools.d`, o Steam Linux Runtime 4.0 na biblioteca principal da Steam e Python 3. No terminal, execute `chmod +x preparar.sh jogar.sh` e depois `./preparar.sh`. A preparação cria um prefixo próprio e copia as preferências de vídeo na primeira instalação.
3. Adicione `jogar.sh` à Steam como jogo não Steam. Nas propriedades do atalho, escolha a resolução 1920 × 1080 e deixe a compatibilidade forçada desativada. O próprio script inicia o Proton.
4. Abra o jogo pela biblioteca. As preferências e os dados de jogador ficam em `compatdata/pfx/drive_c/users/steamuser/Documents/SEGA Rally/Saved Games`. Os dados compartilhados ficam em `compatdata/pfx/drive_c/users/Public/Documents/SEGA Rally/Shared Data`. Preserve `compatdata` ao atualizar estes scripts.

### Atualização da v0.1.1

Feche o jogo e copie `jogar.sh`, `preparar.sh`, `progress.py` e `track_watch.py` para a pasta existente. Confira as permissões dos scripts e mantenha o mesmo atalho, a pasta `compatdata` e a pasta `backups`. Não é preciso preparar o prefixo novamente. A inicialização dentro do Steam Linux Runtime 4.0 corrigiu a tela preta de abertura no Ally. Se o GE-Proton11-19 estiver ausente, os scripts tentam o Proton 11.0 da Steam. Nesse caso, os vídeos iniciais podem exibir barras coloridas.

O painel do carro permite escolher km/h em **Options → Display**. No ROG Ally, o contador mostrou 60 FPS em nove leituras ao longo de 24 segundos de uma corrida rápida em 1080p.

## Progresso

O jogo grava o perfil automaticamente nos pontos de salvamento e o lê na abertura seguinte. Use o mesmo atalho da Steam. O arquivo principal é `SEGA Rally.dat` em `Saved Games`. A tabela de recordes locais é `SR_RANKTABLES.DAT` em `Shared Data/Rank Table`. Ao sair de uma prova, espere a mensagem de salvamento desaparecer antes de fechar o jogo.

Mantenha o salvamento automático ativado no menu de opções. O jogo carrega o perfil, os carros e etapas desbloqueados e os tempos que ele registra. Uma corrida interrompida antes de o jogo gravar o resultado não é retomada do meio.

O lançador verifica as duas pastas a cada dois segundos e na saída normal. O arquivo `progress.py` mantém até cinco versões de cada arquivo alterado em `backups/progress`. Na abertura, ele recupera arquivos ausentes ou vazios usando a cópia mais recente com SHA-256 íntegro. Arquivos não vazios têm prioridade. A verificação garante a integridade da cópia, mas não detecta erros internos do jogo. Para começar do zero, guarde também o histórico fora da pasta da instalação antes de apagar o perfil. Os dados ficam no próprio aparelho.

Para testar a recuperação no Linux, execute `python3 -m unittest test_progress` na pasta dos scripts. Os testes usam dados fictícios em uma pasta temporária.

## Direção progressiva opcional

Este módulo de XInput atua apenas no eixo horizontal do analógico esquerdo do jogador 1. Ele transforma uma inclinação de 25%, 50%, 75% e 100% em aproximadamente 12,3%, 35%, 68% e 100%, respectivamente, antes de o jogo aplicar a própria física. A curva é simétrica e não usa um atraso temporal. Os gatilhos, os demais eixos e os botões passam sem alteração.

Feche o jogo, atualize `jogar.sh` e copie `steering.cpp`, `steering.def` e `install-steering.sh` para a pasta da instalação. Com MinGW de 32 bits, execute `bash install-steering.sh`. Para compilar em outro computador, use `i686-w64-mingw32-g++ -std=c++17 -O2 -Wall -static -s -shared steering.cpp steering.def -o steering.dll` e instale com `bash install-steering.sh ./steering.dll` no Ally. O módulo usa o XInput 1.4 do Proton.

Para voltar ao controle original, feche o jogo e execute `bash install-steering.sh --remove`. Para testar a curva, compile `steering.cpp` com `-DSTEERING_TEST` como executável de 32 bits e rode o teste no Windows ou Wine.

## Desbloqueio local opcional

Com o jogo fechado, fa�a uma c�pia de `Saved Games`, atualize `jogar.sh` e reinstale o m�dulo de dire��o conforme descrito acima. Para habilitar os 34 carros e os 24 trajetos desta edi��o no perfil local, crie um arquivo vazio com `touch game/revo-roster.on`. O lan�ador verifica a vers�o europeia do execut�vel antes de ativar a op��o. � preciso que o controle do jogador 1 esteja conectado.

O m�dulo habilita a sele��o dos itens presentes no perfil. N�o conclui eventos, n�o altera pontua��es e n�o remove as regras de categoria de cada campeonato. O salvamento autom�tico permanece ativo e pode gravar os desbloqueios. Apagar `game/revo-roster.on` interrompe a aplica��o nas pr�ximas sess�es. Para voltar exatamente ao progresso anterior, � necess�ria a c�pia anterior do perfil.

## Linha de corrida opcional

A assistência usa setas espaçadas em 3D. Verde sugere acelerar, amarelo indica aliviar e vermelho recomenda frear. A velocidade de referência é uma estimativa que usa a geometria do percurso, a inclinação e o espaço para frear. A linha não altera a física, a IA nem os tempos.

Com o jogo fechado, prepare o prefixo normalmente. Para compilar a extensão, execute `bash install-guide.sh` com o compilador MinGW de 32 bits `i686-w64-mingw32-g++` disponível. Também é possível compilar em um PC com `i686-w64-mingw32-g++ -std=c++17 -O3 -Wall -static -shared -s guide.cpp bridge.def -o revo.dll` e usar `bash install-guide.sh ./revo.dll` no Ally. Use somente sua própria compilação.

Para atualizar uma instala��o anterior � v0.1.4, troque `guide.cpp` e `routes.py` juntos e reinstale a extens�o. O formato SRL2 substitui o SRL1. O instalador executa `routes.py` com Python 3 e lê os 24 trajetos da sua instalação. O arquivo local `game/revo-line.bin` contém dados derivados dessas pistas. Não o distribua. A extensão usa o DXVK do próprio prefixo. O instalador recusa substituir bibliotecas desconhecidas. Não use outro carregador de D3D9 na mesma pasta.

Para desativar o desenho, crie um arquivo vazio chamado `game/revo-line.off` e abra o jogo novamente. Remova esse arquivo para reativar. O arquivo `track_watch.py` observa apenas a abertura dos arquivos de pista deste jogo. Se o sistema não oferecer essa informação, a extensão estima a pista pela posição da câmera. As versões invertidas podem compartilhar o mesmo trajeto.

A assistência foi ajustada para a câmera externa padrão em tela cheia. A altura é calibrada quando o trajeto aparece. Câmeras com zoom e cenas paradas podem ocultar as setas. Em pista, os dados de profundidade mantêm as setas atrás dos carros. As câmeras de replay, a tela dividida e outras edições do jogo não foram validadas.

## Dificuldade dos adversários

Com o jogo fechado, rode `python3 dificuldade.py facil` na pasta da instalação. O ajuste usa o nível mínimo de IA (0) em asfalto e fora dele nas 102 etapas de campeonato e nos três perfis de corrida rápida de cada uma das 24 pistas da tabela. O jogo lê as tabelas ao iniciar. Para recuperar a configuração de fábrica, feche o jogo e rode `python3 dificuldade.py original`. Os originais ficam em `backups/tabelas-originais`.

Este repositório contém apenas código, configuração e documentação. Os arquivos do jogo e as artes pertencem aos respectivos titulares.
