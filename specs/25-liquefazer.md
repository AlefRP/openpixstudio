# 25 — Liquefazer

Leva 5, parte D, do mapa de lacunas. Deformação local da camada ativa por um pincel, numa
janela própria. Ideia pública de campo de deslocamento com mapeamento para trás **[P]**
(amostragem inversa, a mesma das distorções do motor); fórmulas das ferramentas, números e
regras de interface são decisão própria **[A]**. Nada vem de código de terceiros.

## Modelo

| Item | Regra |
| --- | --- |
| Campo | dois `float` por pixel, `D(p) = (dx, dy)`, no espaço da prévia. Imagem = `original(p + D(p))`, bilinear, com a cor premultiplicada pelo alfa na interpolação; fora da origem, transparente **[P]** |
| Área | retângulo camada ∪ documento: a parte da camada fora da tela também deforma; até `PX_MAX_DIM` por lado, senão recusa com mensagem **[A]** |
| Composição dos toques | cada ferramenta diz de onde vem o conteúdo, `q(p)`; depois do toque, `D'(p) = D(q) + (q − p)` com `D(q)` bilinear no campo de antes. Assim a imagem é sempre amostrada uma vez a partir da original: traços seguidos não acumulam desfoque **[A]** |
| Peso | `w(p) = pressão × queda(|p − c| / raio)`; queda = 1 até `0,9 × densidade` do raio e depois suave (`1 − u²(3 − 2u)`) até 0 na borda **[A]** |
| Espaçamento | um toque a cada ¼ do raio ao longo do segmento **[A]** |

## Ferramentas **[A]**

| Ferramenta | Tecla | `q(p)` por toque |
| --- | --- | --- |
| Empurrar | W | `p − w·Δ`, Δ = movimento do toque, limitado a meio raio; parado não faz nada |
| Reconstruir | R | `D' = D·(1 − 0,5·w)`: volta ao original aos poucos |
| Girar no sentido horário | C | `c + R(−0,35·w rad)(p − c)` |
| Girar no sentido anti-horário | Shift+C | `c + R(+0,35·w rad)(p − c)` |
| Contrair | S | `c + (p − c)(1 + 0,1·w)` |
| Inflar | B | `c + (p − c)(1 − 0,1·w)` |

Com Alt pressionado durante o traço, girar troca de sentido e contrair/inflar trocam entre si.
Todas menos Empurrar continuam agindo com o botão parado (um toque a cada 50 ms).

## Janela (Filtro › Liquefazer…, Ctrl+Shift+X)

| Item | Regra **[A]** |
| --- | --- |
| Habilitação | camada de pixels comum, sem bloqueio (próprio ou herdado), não gerada; transformação pendente é resolvida antes (Aplicar/Descartar/Cancelar) |
| Layout | ferramentas (ícones) à esquerda, prévia no meio, à direita Opções do pincel (Tamanho 2–1500 px, Pressão 0–100 %, Densidade 0–100 %), Reconstruir tudo e Aplicar/Cancelar; 85 % da janela principal, mínimo 600 × 420 |
| Vista | encaixa ao abrir; roda do mouse aproxima no cursor (5 %–3200 %); espaço + arrastar ou botão do meio move; Ctrl+0 encaixa, Ctrl+= e Ctrl+− aproximam e afastam; borda tracejada do documento quando a camada passa dela; círculo do pincel no tamanho da vista |
| Teclas | `[` e `]` mudam o tamanho em 15 %; letras das ferramentas; Enter aplica, Esc cancela |
| Prévia | só a janela mostra a deformação; o documento e a tela principal não mudam até Aplicar. A ponte devolve a área que cada segmento mudou e a janela lê só ela |
| Memória da sessão | ferramenta e pincel voltam como estavam na última abertura, até fechar o programa |
| Aplicar | um estado “Liquefazer”, misturado pela seleção como os filtros (peso da seleção no alfa não premultiplicado); campo nulo não grava nada |
| Cancelar | descarta campo e prévia; nenhum estado |
| Recusa | bloqueio que muda com a janela aberta (automação) recusa na confirmação, com mensagem; documento trocado ou fechado encerra a sessão sem gravar |

## ABI e automação

| Item | Regra |
| --- | --- |
| ABI 10 | `qx_liquify_begin(out[4])` (área da prévia no documento), `qx_liquify_stroke(ferramenta, pincel[3], x0, y0, x1, y1, out[4])` (coordenadas da prévia; out = área que mudou), `qx_liquify_reset()`, `qx_liquify_read(x, y, w, h, out, tamanho)`, `qx_liquify_end(confirmar)`; pincel = tamanho, pressão 0..1, densidade 0..1 |
| Python | `Engine.liquify_begin`, `liquify_stroke`, `liquify_reset`, `liquify_read`, `liquify_end`; `LIQUIFY_TOOLS`, `LIQUIFY_MAX_SIZE` |
| Linha de comando | `layer.liquify tool=push|reconstruct|twirl_cw|twirl_ccw|pucker|bloat points=[[x,y],…] size= pressure= density= repeat=` em pixels do documento; erro se o traço não mudar a camada |

## Verificação

- `tests/test_liquify.c`: campo nulo é identidade; cada ferramenta move o conteúdo no sentido
  esperado; reconstruir volta ao original; entradas inválidas não mudam nada; a operação do
  editor grava um estado, respeita seleção e bloqueio e se desfaz.
- `tests/test_qt_ui.py` (`test_liquify_dialog_cancel_reset_and_commit`): o arrasto deforma só a
  prévia; Cancelar não grava; Reconstruir tudo volta; Aplicar grava um estado; desfazer volta
  aos bytes de antes; camada bloqueada desabilita a ação.
- `tests/test_cli.py` (`test_liquify_command`).

## Limites conhecidos

- Sem desfazer por traço dentro da janela (só Reconstruir e Reconstruir tudo), sem
  congelar/descongelar máscara, sem malha visível nem fundo com as outras camadas.
- Sem as ferramentas de alisar, deslocar à esquerda e reconhecimento de rosto.
- Uma camada por vez; a máscara de camada não acompanha a deformação.
