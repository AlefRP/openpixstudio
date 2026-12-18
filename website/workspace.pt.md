# O seu espaço de trabalho

O OpenPix Studio guarda os seus documentos onde você os colocou, e mais nada. Tudo de que o
programa precisa — o que você escolhe nas Preferências, as cópias que ele faz enquanto você
trabalha, o registro que ele escreve quando algo dá errado — fica no lugar que cada sistema
reserva para isso. Esta página diz onde, para você poder guardar uma cópia, levar para outra
máquina ou simplesmente jogar fora.

## Onde fica cada coisa

O programa não inventa pasta nenhuma. Ele pergunta ao sistema onde ficam configurações e dados
de aplicativo e usa a resposta, e é por isso que os caminhos mudam:

| O que | Windows | macOS | Linux |
| --- | --- | --- | --- |
| Preferências | `HKCU\Software\OpenPixStudio\OpenPixStudio` | `~/Library/Preferences/` | `~/.config/OpenPixStudio/` |
| Cópias para recuperação | `%APPDATA%\OpenPixStudio\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `~/.local/share/OpenPixStudio/` |
| Registros de falha | `%LOCALAPPDATA%\OpenPixStudio\logs\` | `~/Library/Logs/OpenPixStudio/` | `~/.local/state/openpixstudio/logs/` |
| Arquivo de controle | `%LOCALAPPDATA%\OpenPixStudio\` | `~/Library/Application Support/OpenPixStudio/` | `$XDG_RUNTIME_DIR/openpixstudio/` |

No Windows as preferências são a única coisa que não é arquivo: o Qt as grava no registro, na
chave acima — `HKCU` é `HKEY_CURRENT_USER`. Nos outros dois são um arquivo de texto que você pode abrir e ler.

Dentro da pasta de dados o nome aparece duas vezes — `OpenPixStudio/OpenPixStudio` — porque a
organização e o aplicativo se chamam a mesma coisa, e as cópias ficam numa subpasta
`recuperacao` dela.

Nada disso guarda as suas imagens. Apagar qualquer um desses lugares custa configurações e
cópias ainda não salvas, nunca um documento que você mesmo salvou.

## O que as preferências guardam

As Preferências têm quatro seções e um campo de busca, porque configuração que você não acha é
o mesmo que configuração que não existe. As mudanças valem na hora — não há botão OK para você
esquecer de apertar.

**Interface** é o idioma, o tema e a cor de destaque. O idioma vale ao abrir o programa de
novo; a janela que está aberta continua como está, em vez de se redesenhar em volta de você no
meio de uma edição. A cor de destaque é usada com parcimônia — a aba ativa, a ferramenta ativa,
o botão principal —, para marcar o que você está fazendo em vez de colorir tudo.

**Tela** é o encaixe: se pontos perto de uma linha se prendem a ela, até 8 pixels de tela, e
quais linhas contam — guias, grade e os limites do documento. A grade só atrai enquanto está à
mostra, então ligá-la em Exibir faz duas coisas de uma vez.

**Arquivos** é a qualidade JPEG com que o diálogo Exportar começa, de quanto em quanto tempo as
cópias de recuperação são feitas, e a lista de arquivos recentes, com um botão para limpá-la.

**Automação** é um interruptor só, desligado até você ligar: se a linha de comando pode dirigir
esta janela. A [página de automação](automation.md) conta o que isso abre e o que ele se recusa
a fazer.

## Cópias para recuperação

A cada dois minutos, cada documento que você alterou desde a última cópia é gravado como um
arquivo `.opx` na pasta de dados acima. A cópia não muda o caminho do seu documento e não o
marca como salvo: é cópia, não é salvamento, e a barra de título continua dizendo a verdade
sobre o que ainda não foi salvo.

Você pode mudar o intervalo de um minuto a sessenta, ou desligar, em Arquivos. Dois minutos é o
padrão por ser curto o bastante para que perder esse tanto de trabalho seja um aborrecimento, e
não uma perda, e longo o bastante para um documento grande não estar sendo gravado o tempo todo.

Documento salvo ou fechado apaga a própria cópia. Então, no uso normal, a pasta fica vazia a
maior parte do tempo, e o que está nela é só o que ainda não foi salvo.

## Quando o programa fecha sem avisar

Cada execução do programa tem o seu próprio índice de cópias e mantém uma trava sobre ele. É
assim que, ao abrir, o programa distingue as cópias de uma execução que terminou direito das
cópias de uma que não terminou — uma queda, falta de energia, um encerramento forçado.

Se achar as do segundo tipo, ele as oferece a você:

> O OpenPix Studio foi fechado sem salvar estes documentos. Recuperar as cópias automáticas?

com três respostas. **Recuperar** abre os documentos, não salvos e com os nomes que tinham,
para você olhar e salvar onde quiser. **Descartar** apaga as cópias. **Depois** deixa tudo como
está e pergunta de novo na próxima vez — que é a resposta certa quando você não tem certeza,
porque não custa nada.

A pergunta só aparece quando há o que oferecer. Um encerramento limpo não deixa nada para trás
sobre o que perguntar.

## Quando algo dá errado

Um aplicativo empacotado não tem console, então um erro sem para onde ir simplesmente
desapareceria. Em vez disso, um erro não tratado é escrito na pasta de registros acima, um
arquivo por dia, e o programa avisa você uma vez que aquilo aconteceu, em vez de abrir uma
janela a cada erro.

O registro guarda o traceback, a versão e o sistema — o que um relato de defeito precisa. Não
guarda imagem nem conteúdo de documento. O registro de um dia para em um megabyte e continua
num arquivo numerado, até oito deles, para que um erro que se repete em laço não encha o seu
disco.

Se o programa não abrir de jeito nenhum, o registro é o primeiro lugar para olhar, e anexar o
arquivo do dia a um [relato de defeito](contributing.md) poupa uma rodada de perguntas.

## Recomeçar do zero

Para deixar o programa como ele chegou, sem tocar nos documentos que você salvou: feche-o,
apague as preferências — a chave do registro no Windows, o arquivo no macOS e no Linux — e abra
de novo. Ele volta com o tema padrão, o idioma padrão do seu sistema, a lista de recentes vazia
e o interruptor da automação desligado.

Apagar também a pasta de dados joga fora as cópias de recuperação que ainda estiverem lá, o que
só importa se houver um documento esperando para ser recuperado.
