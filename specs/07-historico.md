# 07 — Histórico

## Modelo **[A]**

- O histórico é uma lista linear de estados: `(rótulo, cópia rasa do documento)`.
- O primeiro estado é o documento aberto/criado (“Abrir” ou “Novo”).
- Cada ação concluída (traço, comando, OK num diálogo) grava **um** estado com rótulo em português.
- Limite padrão: 50 estados; ao passar do limite, o mais antigo é descartado.

## Operações **[A]**

| Operação | Atalho | Efeito |
| --- | --- | --- |
| Desfazer | Ctrl+Z | volta um estado |
| Refazer | Ctrl+Shift+Z ou Ctrl+Y | avança um estado |
| Ir para estado | clique no painel Histórico | volta/avança direto |

Gravar um novo estado depois de desfazer descarta os estados à frente.

## Custo de memória **[A]**

Graças à cópia na escrita (ficha 01), um estado guarda referências para os rasters; só as camadas
alteradas pela ação ocupam memória nova.

## Estado “sujo” **[A]**

O documento está modificado quando o estado atual difere do último salvo. Fechar um documento
modificado pede confirmação.
