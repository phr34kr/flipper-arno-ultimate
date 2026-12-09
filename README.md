# Arno Ultimate para Flipper Zero

App para controlar ventiladores de teto **Arno Ultimate** com o Flipper Zero, substituindo o controle remoto original (433,92 MHz).

Liga/desliga, velocidade, luz, inversão da rotação e configuração de canal, numa interface no mesmo estilo do controle universal de ventiladores do app Infrared.

<p align="center"><img src="docs/screenshot.png" alt="Tela principal" width="192"></p>

## Compatibilidade

| Modelo | Status |
|---|---|
| Arno Ultimate VX13 | ✅ Testado |
| Arno Ultimate VX14 | ❓ Provável (não testado) |
| Arno Ultimate VX15 | ❓ Provável (não testado) |

Testou em outro modelo? Abra uma issue contando se funcionou.

| Firmware | Arquivo |
|---|---|
| Oficial | `arno_ultimate-oficial-unleashed.fap` |
| Unleashed | `arno_ultimate-oficial-unleashed.fap` |
| Momentum | `arno_ultimate-momentum.fap` |

Use o arquivo certo para o seu firmware. Com o arquivo errado, o Flipper mostra "APP TOO NEW" ou "APP TOO OLD" e não abre o app.

## Instalação

1. Baixe o `.fap` do seu firmware na página de [Releases](../../releases).
2. Copie para o cartão SD do Flipper em `apps/Sub-GHz/`, usando o qFlipper, o app Flipper Mobile ou um leitor de cartão.
3. No Flipper, abra **Apps → Sub-GHz → Arno Ultimate**.

## Uso

| Botão | Ação |
|---|---|
| ⏻ ON/OFF | Liga/desliga o ventilador (alterna) |
| 💡 LUZ | Liga/desliga a luz (alterna) |
| ⟲ INVERTE | Inverte a rotação |
| ▲ / ▼ VELOC | Aumenta / diminui a velocidade |
| ▦ CANAL | Configura as chaves seletoras |

Navegue com o direcional, aperte **OK** para enviar e **Voltar** para sair.

- Velocidade e inversão só funcionam com o ventilador girando.
- Enquanto o ventilador está desacelerando, ele ignora comandos. Espere parar de girar.

## Canal (chaves seletoras)

O controle original tem 4 chaves internas, marcadas "ON" e "KE" em cima e numeradas de 1 a 4 embaixo. O receptor do ventilador tem chaves iguais, e o ventilador só obedece se as duas configurações forem iguais. De fábrica, todas vêm **para baixo**.

Se você mudou as chaves do seu ventilador, abra **CANAL** no app e coloque as chaves na mesma posição:

<p align="center"><img src="docs/canal.png" alt="Tela de canal (chaves seletoras)" width="384"></p>


- ◀ / ▶ escolhem a chave;
- ▲ / ▼ colocam a chave para cima ou para baixo;
- **OK** ou **Voltar** salvam e voltam.

A configuração fica salva no SD.

## Protocolo

O sinal foi medido de um controle original.

- Modulação OOK em 433,92 MHz.
- Cada quadro tem um preâmbulo de 7× (alto 1100 µs, baixo 900 µs), mais um alto de 1100 µs, seguido de 16 bits e de um baixo de 900 µs.
- Bit 0 = baixo 1398 µs + alto 601 µs. Bit 1 = baixo 350 µs + alto 1649 µs.
- O nível alto do último bit é estendido em 3840 µs (sincronismo).
- O controle repete o quadro de 9 a 20 vezes; o app envia 12.
- O código é fixo, sem rolling code.

Os 16 bits são o endereço (8 bits) seguido do comando (8 bits):

**Endereço = `0x10` + chave1×8 + chave2×4 + chave3×2 + chave4×1** (chave para cima = 1)

| Comando | Byte |
|---|---|
| Liga/desliga | `0x55` |
| Velocidade + | `0xF0` |
| Velocidade − | `0x0F` |
| Luz | `0xAA` |
| Inverte | `0xCC` |

Exemplo: com todas as chaves para baixo, o código da luz é `0x10AA`.

## Compilar

É preciso ter o [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) instalado (`pip install ufbt`). Escolha o SDK do seu firmware:

```sh
# Oficial / Unleashed
ufbt update --index-url=https://update.flipperzero.one/firmware/directory.json --channel=release
# Momentum
ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release

cd app
ufbt            # compila
ufbt launch     # compila, instala e abre no Flipper conectado
```

Os ícones de luz e canal e os rótulos em português são gerados por `app/gen_icons.py` (precisa do Pillow).

## Avisos

- Projeto independente, **sem nenhuma afiliação com a Arno**. "Arno" e "Ultimate" são marcas dos seus donos.
- Use apenas no seu próprio ventilador. Ventiladores no mesmo canal respondem a qualquer controle, inclusive ao Flipper.
- Sem garantia de nenhum tipo. Veja a [licença](LICENSE).

## Licença

[GPL-3.0](LICENSE)
