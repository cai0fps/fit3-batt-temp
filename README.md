# BattTemp — Monitor de Bateria & Temperatura para Galaxy Fit 3

App nativo **`.f3x`** para o **Samsung Galaxy Fit 3 (`SM-R390`)** usando o **[fit3-toolkit](https://github.com/yksen/fit3-toolkit)** (firmware **`R390XXU0AZA3`**).

![Ícone BattTemp](assets/icon.png)

## Prévia do layout
![Prévia aproximada do BattTemp](assets/preview.png)

<sub>Prévia simulada no PC (256×402) — não é captura direta do relógio.</sub>

## Funcionalidades
- **Layout estilo One UI Watch**: cartão principal com a porcentagem em fonte grande, barra em pílula e estado de carga; dois blocos lado a lado (temperatura e voltagem) e botão em pílula.
- **Porcentagem real da bateria** com barra colorida dinâmica (verde / amarelo / vermelho).
- **Temperatura interna da bateria (°C)** com decodificação IEEE-754 em aritmética inteira pura (sem `libc`/`libgcc`) e cor dinâmica por faixa térmica.
- **Voltagem da bateria (V)** com 3 casas decimais.
- **Status do carregador** (`Na bateria` / `Carregando` / `Carregada` / `Bateria fraca` / `Erro de leitura`).
- **Leituras robustas**: valores inválidos (NaN, infinito, zero ou fora da faixa física) aparecem como `--` em vez de números falsos; falhas temporárias mantêm o último valor válido da porcentagem.
- **Atualização automática** a cada 2 segundos + botão **`Atualizar`** com feedback tátil.

> **Nota:** o Galaxy Fit 3 não possui sensor de temperatura corporal ou ambiente. A temperatura exibida vem do termistor interno da bateria — no pulso ela sofre influência do calor da pele e, carregando, do circuito de carga.

## Compatibilidade
- **Modelo:** Samsung Galaxy Fit 3 (`SM-R390`)
- **Firmware:** **`R390XXU0AZA3`** (exigência do `fit3-toolkit`)
- **Loader:** [yksen/fit3-toolkit](https://github.com/yksen/fit3-toolkit) (Application Hub)

## Endereços e campos verificados no hardware
| Leitura | Endereço / Chave | Formato | Exemplo |
|---|---|---|---|
| Porcentagem (`0..100`) | `power_ctrl(1, &pct, 1)` (`0x2c0a9e24`) | `u32` | `55` → `55%` |
| Status do carregador | `kvb_read(0x30, raw, 36, 0)` `+0x13` | `u8` | `0` → `Na bateria` |
| Temperatura da bateria | `kvb_read(0x30, raw, 36, 0)` `+0x1c` | `float` LE (IEEE-754) | `0x42100000` → `36.0 C` |
| Voltagem da bateria | `kvb_read(0x30, raw, 36, 0)` `+0x20` | `float` LE (IEEE-754) | `0x40791687` → `3.892 V` |

## Instalação
1. Baixe [`dist/battery_temp.f3x`](dist/battery_temp.f3x) (confira o hash em [`dist/SHA256SUMS.txt`](dist/SHA256SUMS.txt)).
2. Copie o arquivo para o seu Android (ex.: `Download/fit3-apps/`).
3. Abra o app **`fit3-toolkit`** → aba **Apps** → selecione `battery_temp.f3x` e instale via Bluetooth.

## Como compilar
Requisitos:
- Repositório [yksen/fit3-toolkit](https://github.com/yksen/fit3-toolkit)
- `arm-none-eabi-gcc`
- Python 3 com `numpy` e `Pillow`

```bash
python3 -I <fit3-toolkit>/src/f3x/build_f3x.py src/battery_temp.c dist/battery_temp.f3x --name "BattTemp" --icon assets/icon.png
python3 -I <fit3-toolkit>/src/f3x/build_f3x.py --check dist/battery_temp.f3x
```

Testes no PC (decodificação IEEE-754 e formatação):
```bash
gcc -Wall -I <fit3-toolkit>/src/watch -I src tests/test_batt_fmt.c -o /tmp/test_batt_fmt && /tmp/test_batt_fmt
```

Para regenerar o ícone `64×64` (grava em `assets/icon.png`):
```bash
python3 scripts/make_icon.py
```

## Aviso
Projeto não oficial e experimental, sem vínculo com a Samsung. Apps `.f3x` rodam sem *sandbox* no relógio — instale e use por sua conta e risco.

## Licença
Apache License 2.0 — veja [`LICENSE`](LICENSE).
