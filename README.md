# Controlador de Temperatura PID com Interface Touch (ESP32 + LVGL)

Firmware para Arduino (ESP32) que implementa um controlador de temperatura PID com interface gráfica local em display LCD com touch, usando o sensor termopar **MAX6675** e acionamento de carga via **SSR** (relé de estado sólido).

O projeto foi desenvolvido sobre o ecossistema **ESP32_Display_Panel** (Espressif/VIEWE) e **LVGL v8.4.0**, com a lógica de controle e a interface do usuário escritas em um sketch Arduino (`simple_port.ino`).

---

## Sumário

- [Funcionalidades](#funcionalidades)
- [Hardware e pinagem](#hardware-e-pinagem)
- [Lógica de controle](#lógica-de-controle)
- [Interface gráfica](#interface-gráfica)
- [Estrutura do repositório](#estrutura-do-repositório)
- [Compilação e gravação](#compilação-e-gravação)
- [Configuração](#configuração)
- [Monitor serial](#monitor-serial)
- [Créditos e licenças de terceiros](#créditos-e-licenças-de-terceiros)

---

## Funcionalidades

- Leitura de temperatura via termopar tipo K com MAX6675.
- Controle PID com `QuickPID`, saída em porcentagem (0–100%) convertida em acionamento proporcional no tempo do SSR.
- Ajuste de setpoint pela tela (`+` / `-`, mínimo de 20 °C).
- Botão `ON / OFF` para ativar/desativar o controle.
- Proteção por sobretemperatura: desliga o SSR quando a temperatura excede `setpoint + 25 °C`.
- Gráfico em tempo real com as curvas de temperatura e setpoint.
- Controle de brilho do backlight por slider (10–100%).
- Toque longo na tela (1 s) liga/desliga o display.
- Log periódico de temperatura, setpoint e saída no monitor serial.

---

## Hardware e pinagem

A pinagem está definida no início de `Modelos/simple_port/simple_port.ino`:

| Sinal | GPIO | Descrição |
| --- | :---: | --- |
| `PIN_SCK` | 12 | Clock SPI do MAX6675 |
| `PIN_CS` | 10 | Chip Select do MAX6675 |
| `PIN_SO` | 11 | Saída de dados (MISO) do MAX6675 |
| `SSR_PIN` | 13 | Acionamento do SSR (ativo em nível alto) |
| `LCD_BL_PIN` | 2 | Backlight do LCD (PWM via `analogWrite`) |

> **Atenção:** confirme que os GPIOs utilizados (10, 11, 12, 13 e 2) não entram em conflito com os pinos do display/touch da sua placa. A placa é inicializada pelo `ESP32_Display_Panel` através de `board->init()` e `board->begin()`.

O display e o touch são inicializados automaticamente pelo `Board` do `ESP32_Display_Panel` e integrados ao LVGL pela camada `lvgl_v8_port` (presente no sketch).

---

## Lógica de controle

Parâmetros atuais em `simple_port.ino`:

| Parâmetro | Valor |
| --- | --- |
| Setpoint inicial | 50 °C (mínimo 20 °C, incremento de 1 °C) |
| `Kp` | 8.0 |
| `Ki` | 0.05 |
| `Kd` | 15.0 |
| Saída | 0–100% |
| Período de amostragem do PID | 500 ms |
| Modo derivativo | `dOnMeas` (derivada sobre a medição) |
| Modo proporcional | `pOnError` (proporcional sobre o erro) |
| Anti-windup | `iAwClamp` |
| Limite de proteção | `temperatura > setpoint + 25 °C` |

### Ciclo de execução

1. **Leitura do sensor (500 ms):** `readCelsius()` é validado; leituras `NaN` ou fora da faixa `-10 °C` a `500 °C` são descartadas.
2. **Proteção:** se `temperatura > setpoint + 25 °C`, o SSR é forçado a `LOW` e o estado exibido passa a ser `PROTECAO`.
3. **PID:** `myPID.Compute()` é executado somente quando o sistema está ligado. Ao ligar, o PID entra em modo automático; ao desligar, entra em modo manual, zera a saída e desliga o SSR.
4. **Acionamento do SSR (100 ms):** a saída percentual do PID é acumulada em `bfAccumulator`; quando atinge 100, o SSR é mantido em `HIGH` por um ciclo de 100 ms e o acumulador é decrementado em 100. Isso resulta em um duty cycle médio equivalente à saída calculada pelo PID.
5. **Atualização da interface (500 ms):** labels, status, gráfico e log serial são atualizados com proteção do mutex do LVGL (`lvgl_port_lock` / `lvgl_port_unlock`).

---

## Interface gráfica

A tela é montada em `setup()` sobre a tela padrão do LVGL:

- **Indicadores:** temperatura atual (`TEMP`), setpoint (`SET`), status (`OFF`, `PID ATIVO`, `PROTECAO`), saída do PID (`OUT`) e aviso de aquecimento/proteção (`AQUECENDO` / `! PROTECAO`).
- **Controles:** botões `+` e `-` para o setpoint, botão `ON / OFF`, e slider de brilho (10–100%).
- **Gráfico:** `LV_CHART_TYPE_LINE` com 300×220 px, 60 pontos, duas séries (vermelho = temperatura, azul = setpoint) e escala Y ajustada dinamicamente.
- **Toque longo:** manter o dedo pressionado por 1 s alterna o display entre ligado e desligado.

---

## Estrutura do repositório

```text
.
├── .gitignore                          # ignora /hardware e /libraries locais
├── README.md                           # este documento
├── docs/
│   ├── referencia_lvgl_simple_port.md  # README original do exemplo LVGL Simple Porting (Espressif/VIEWE)
│   └── referencia_adafruit_max6675/    # metadados e cópia de referência da biblioteca MAX6675 (Adafruit)
│       ├── keywords.txt
│       ├── library.properties
│       └── max6675.h
└── Modelos/
    └── simple_port/                    # sketch Arduino (pasta = nome do .ino)
        ├── simple_port.ino             # aplicação: pinos, PID, lógica e UI LVGL
        ├── lvgl_v8_port.cpp            # porta LVGL v8 para LCD/touch (Espressif)
        ├── lvgl_v8_port.h
        ├── max6675.cpp                 # driver MAX6675 (Adafruit, domínio público)
        ├── max6675.h
        ├── esp_panel_board_custom_conf.h
        ├── esp_panel_board_supported_conf.h
        ├── esp_panel_drivers_conf.h
        ├── esp_utils_conf.h
        ├── lv_conf.h                   # configuração do LVGL v8.4.0
        └── examples/
            ├── lcdthermocouple/        # exemplo Adafruit: MAX6675 + LCD
            └── serialthermocouple/     # exemplo Adafruit: MAX6675 via serial
```

Os arquivos de configuração (`*_conf.h`) e a camada `lvgl_v8_port` permanecem na raiz do sketch porque o Arduino IDE exige que o sketch e seus headers estejam na pasta com o mesmo nome do `.ino` (`simple_port`).

---

## Compilação e gravação

### Pré-requisitos

- Arduino IDE com suporte à plataforma **ESP32** (ou `arduino-cli`).
- Bibliotecas:
  - **ESP32_Display_Panel** (Espressif/VIEWE)
  - **esp-lib-utils** (dependência do ESP32_Display_Panel)
  - **lvgl** — versão **8.4.0**
  - **QuickPID**
- O driver `max6675.cpp/.h` já está incluído no próprio sketch.

### Passos

1. Instale as bibliotecas listadas acima.
2. Abra `Modelos/simple_port/simple_port.ino` no Arduino IDE.
3. Selecione a placa ESP32 correspondente ao seu hardware.
4. Configure os arquivos de configuração do display (veja a seção [Configuração](#configuração)).
5. Compile e grave na placa.

---

## Configuração

Os arquivos de configuração do `ESP32_Display_Panel` e do LVGL ficam em `Modelos/simple_port/`:

- `esp_panel_board_supported_conf.h` — para placas suportadas: habilite `ESP_PANEL_BOARD_DEFAULT_USE_SUPPORTED` e descomente a definição da placa.
- `esp_panel_board_custom_conf.h` — para placas customizadas: habilite `ESP_PANEL_BOARD_DEFAULT_USE_CUSTOM` e ajuste os parâmetros do hardware.
- `esp_panel_drivers_conf.h` — configuração dos drivers do painel.
- `esp_utils_conf.h` — configuração do `esp-lib-utils`.
- `lv_conf.h` — configuração do LVGL v8.4.0.

Instruções detalhadas do exemplo original estão em [`docs/referencia_lvgl_simple_port.md`](docs/referencia_lvgl_simple_port.md). Ajustes de buffer, tarefa e anti-tearing do LVGL podem ser feitos em `lvgl_v8_port.h`.

---

## Monitor serial

A porta serial é inicializada a **115200 baud**. A cada 500 ms o firmware imprime:

```text
T=48.5 SP=50 OUT=32
```

Onde `T` é a temperatura medida (°C), `SP` é o setpoint (°C) e `OUT` é a saída do PID (%). Na inicialização é exibida a mensagem `VERSAO A — analogWrite.`.

---

## Créditos e licenças de terceiros

- **`lvgl_v8_port.cpp/.h` e arquivos `esp_*_conf.h`** — Espressif Systems / VIEWE, sob licença **Apache-2.0** (cabeçalhos SPDX preservados) e **CC0-1.0** no port LVGL.
- **`max6675.cpp/.h`** — biblioteca MAX6675 da **Adafruit**, marcada como **domínio público** nos arquivos-fonte.
- **`examples/`** — exemplos públicos da Adafruit para o MAX6675.
- **LVGL** e **QuickPID** — bibliotecas externas instaladas separadamente, sob suas próprias licenças.

Os arquivos de referência da Adafruit e o README original do exemplo Espressif foram mantidos em `docs/` apenas como documentação histórica.
