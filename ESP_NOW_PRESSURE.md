# Integracao ESP-NOW com transdutor de pressao

Este repositorio agora tem dois firmwares:

- `src/main.cpp`: ESP32 da tela TFT. Recebe a pressao por ESP-NOW e atualiza a interface.
- `transmitter_ads1115_espnow/src/main.cpp`: ESP32 do transdutor. Le o ADS1115 e envia os dados por ESP-NOW.

## ESP32 da tela

Abra a pasta raiz do repositorio no PlatformIO e grave normalmente:

```bash
pio run --target upload
```

A tela inicia em `SEM SINAL` ate receber o primeiro pacote do transmissor. Se ficar mais de 3 segundos sem receber pacote, volta para `SEM SINAL`.

No teste feito neste computador, a porta serial da tela foi:

```text
COM3
```

## ESP32 do transdutor

Abra a pasta `transmitter_ads1115_espnow` no PlatformIO e grave o transmissor:

```bash
pio run --target upload
```

O transmissor usa broadcast ESP-NOW, entao nao precisa configurar o MAC da tela.

No teste feito neste computador, a porta serial do ESP32 do transdutor foi:

```text
COM4
```

Se o ADS1115 ainda nao estiver conectado, o transmissor entra automaticamente em
modo de teste e envia uma pressao simulada. A serial mostra:

```text
Modo teste: ADS1115 ausente, enviando pressao simulada.
```

Amanha, ao conectar o ADS1115 no endereco `0x48`, o mesmo firmware passa a usar
a leitura real.

## Ligacao do ADS1115

Para transdutor 4-20 mA com resistor shunt de 150 ohms no lado baixo:

```text
ADS1115 VDD  -> 3V3 do ESP32
ADS1115 GND  -> GND comum
ADS1115 SDA  -> GPIO 21 do ESP32
ADS1115 SCL  -> GPIO 22 do ESP32
ADS1115 ADDR -> GND
ADS1115 ALRT -> sem ligar
ADS1115 A0   -> ponto entre a saida do transdutor e o resistor shunt
ADS1115 A1   -> sem ligar
ADS1115 A2   -> sem ligar
ADS1115 A3   -> sem ligar
```

Com `ADDR` ligado ao GND, o endereco I2C do ADS1115 e `0x48`, que e o endereco
usado no firmware:

```cpp
ads.begin(0x48);
```

O codigo le o canal `A0` do ADS1115, nao um pino analogico do ESP32:

```cpp
ads.readADC_SingleEnded(0);
```

Ligacao do loop 4-20 mA com shunt no lado baixo:

```text
Fonte + ---- Transdutor
Saida do transdutor ---- ADS1115 A0
ADS1115 A0 ---- resistor 150 ohms ---- GND comum
GND comum ---- GND da fonte / GND do ESP32 / GND do ADS1115
```

Com 150 ohms:

- 4 mA gera 0,6 V
- 20 mA gera 3,0 V

Por isso o ADS1115 esta configurado com `GAIN_ONE`, faixa de +/-4,096 V.

## Ajuste de escala

No transmissor, ajuste conforme o transdutor:

```cpp
constexpr float PRESSURE_MIN = 0.0f;
constexpr float PRESSURE_MAX = 10.0f;
```

O receptor da tela esta desenhado para 0 a 10 bar. Se usar outra unidade ou faixa, ajuste tambem os textos e limites em `src/main.cpp`.
