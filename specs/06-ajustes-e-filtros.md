# 06 — Ajustes e filtros

Todos operam na **camada ativa**, ponderados pela seleção, com **prévia ao vivo** na caixa de diálogo:
OK grava um estado no histórico; Cancelar restaura os pixels originais **[A]**. Canais em 0..1; alfa
preservado, salvo indicação.

## Ajustes

| Ajuste | Atalho | Parâmetros | Regra |
| --- | --- | --- | --- |
| Inverter | Ctrl+I | — | `v' = 1 − v` **[P]** |
| Dessaturar | Ctrl+Shift+U | — | `v' = 0,299R + 0,587G + 0,114B` (luma Rec. 601) **[P]** |
| Brilho/Contraste | — | brilho −150..150; contraste −50..100 | `v' = (v − 0,5)·k + 0,5 + brilho/255`, `k = tan((contraste/100 + 1)·π/4)` **[A]** |
| Níveis | Ctrl+L | entrada preto/branco 0..255; gama 0,1..9,99; saída preto/branco | `t = clamp((v − ep)/(eb − ep))`; `t = t^(1/gama)`; `v' = sp + t·(sb − sp)` **[P]** |
| Matiz/Saturação | Ctrl+U | matiz −180..180°; saturação −100..100; luminosidade −100..100 | em HSL: `h += matiz`; saturação `s' = s·(1 + sat/100)` se `sat ≤ 0`, senão `s + (1 − s)·sat/100`; luminosidade mistura com preto (negativa) ou branco (positiva) na fração `|lum|/100` **[A]** |
| Limiar | — | nível 1..255 | branco se `luma ≥ nível/255`, senão preto **[P]** |
| Posterizar | — | níveis 2..255 | `v' = round(v·(n − 1))/(n − 1)` **[P]** |
| Equalizar | — | — | equalização de histograma da luma, aplicada como ganho por canal **[P]** |

Conversões RGB ↔ HSL/HSV: fórmulas clássicas de Smith/Foley **[P]**.

## Filtros

| Filtro | Parâmetros | Regra |
| --- | --- | --- |
| Desfoque gaussiano | raio 0,1..250 px (= desvio padrão σ) **[A]** | σ < 2: convolução separável exata (núcleo de ±3σ); σ ≥ 2: três desfoques de caixa sucessivos com larguras calculadas para aproximar a gaussiana **[P]** (técnica também descrita para `feGaussianBlur` em SVG) |
| Desfoque de caixa | raio 1..500 px | média numa janela `(2r+1)²`, separável, com somas acumuladas **[P]** |
| Máscara de nitidez | quantidade 1..500 %; raio 0,1..250; limiar 0..255 | `d = v − gauss(v)`; se `|d|·255 ≥ limiar`: `v' = v + quantidade·d` **[P]** |
| Adicionar ruído | quantidade 0..100 %; uniforme/gaussiano; monocromático | ruído determinístico por posição **[A]**; uniforme em `±quantidade/2`; gaussiano com σ = quantidade/4 |
| Pixelizar (mosaico) | célula 2..200 px | média da célula (pré-multiplicada) |
| Encontrar bordas | — | magnitude de Sobel por canal, invertida (bordas escuras sobre branco) **[P]** |
| Entalhe | ângulo 0..360°; altura 1..10 px; quantidade 1..500 % | cinza médio + derivada direcional da luma × quantidade **[A]** |

Desfoques operam em alfa **pré-multiplicado** para não escurecer bordas transparentes **[P]**.

## Fontes de análise para filtros e LUT **[E]**

A ficha `knowledge-base/spec/06-filtros-e-efeitos-revisados.md` está **filtrada** (fase B completa
em 09/12/2026, F-0050 a F-0069) e descreve, como contrato observável — operação, parâmetros,
profundidades, máscara e formatos —, quatro Operações que o roadmap desta ficha pode aproveitar:

| Operação | Contrato observado | Uso previsto |
| --- | --- | --- |
| Média por canal | média de uma região com máscara (> 127), 8/16/32 bits, arredondamento inteiro | filtro Média (leva 4) |
| Nuvens fractais | cores de frente e fundo, semente persistida, variante de diferença | filtro Nuvens / Nuvens por diferença (leva 4) |
| Compressão de gamute NTSC | matriz de luminância/crominância e reescala de gama | filtro Cores NTSC (leva 4) |
| Exportação de LUT 3D | `.cube`, `.csp`, `.3dl` e perfil ICC | exportação pendente; ler e aplicar `.cube` está na ficha 29 (0.18) |

Os itens de ficha que eram ABI de plug-in do hospedeiro (despacho por seletor, suítes, códigos de
erro internos, ganchos de aceleração) foram **removidos no filtro** e não devem ser usados. Os
limites da ficha (revisão estática, sem teste de comportamento) valem para qualquer uso.

