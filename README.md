# Supervisório de Pressão — ISM Engeenigering Systems

Projeto demonstrativo de um sistema supervisório de pressão usando uma ESP32 e
uma tela TFT SPI de 3,5" com resolução de 480 × 320 pixels e controlador
ILI9488.

A interface exibe uma pressão simulada entre 0 e 10 bar, barra proporcional,
limites de alarme, tendência e estado operacional. O código possui um ponto
identificado para substituir a simulação pela leitura de um sensor real.

## Hardware

- ESP32 Dev Module
- Tela TFT SPI 3,5" 480 × 320, ILI9488
- Cabos de conexão
- Fonte de alimentação adequada para a tela

## Ligações

| Sinal da tela | GPIO da ESP32 |
| --- | ---: |
| CS | 5 |
| RST | 33 |
| DC | 27 |
| MOSI | 23 |
| SCLK | 18 |
| MISO | 19 |

Os pinos de alimentação e iluminação da tela devem ser ligados conforme as
especificações do módulo utilizado. A ESP32 trabalha com sinais lógicos de
3,3 V.

## Recursos da interface

- Identificação **ISM Engeenigering Systems**
- Crédito **Projeto de Rafael C. Melo**
- Escala de 0 a 10 bar
- Indicação numérica e barra proporcional
- Limites baixo e alto
- Estados normal, atenção e alarme
- Indicação de tendência
- Orientação em paisagem girada em 180°

## Ambiente de desenvolvimento

O projeto utiliza:

- PlatformIO
- Framework Arduino para ESP32
- Biblioteca `TFT_eSPI`

A configuração do driver, dos pinos e da frequência SPI está em
`platformio.ini`.

## Compilar

No terminal do PlatformIO:

```bash
pio run
```

## Gravar na ESP32

Com a placa conectada:

```bash
pio run --target upload
```

Para acompanhar as medições simuladas pela porta serial:

```bash
pio device monitor --baud 115200
```

## Usar um sensor real

Em `src/main.cpp`, localize no `loop()` a linha que calcula a variável
`pressure`. Substitua a simulação pela leitura e conversão do sensor, mantendo
o resultado em bar dentro da faixa de 0 a 10.

## Autor

Projeto de Rafael C. Melo — ISM Engeenigering Systems.

