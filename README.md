# WallAce

### Produto: Sistema de Alarmes Remotamente Configurável

### Integrantes: Caio Hygino Perlin, Caio Ricarte Loyer e Murilo Toledo

## Objetivo do Projeto

Criar um sistema IoT de detecção e monitoramento de movimento utilizando um ESP32 e um sensor infravermelho de obstáculo, permitindo o acompanhamento das detecções em tempo real por meio de um dashboard web e o controle remoto dos feedbacks físicos do dispositivo.

## A Necessidade (Por que construir?)

Ambientes residenciais, comerciais ou institucionais podem necessitar de uma forma simples de identificar movimentações e acompanhar esses eventos remotamente. Soluções tradicionais de monitoramento podem ser mais complexas, caras ou pouco flexíveis para projetos de pequeno porte. O WallAce busca oferecer uma alternativa simples e conectada, capaz de registrar detecções de movimento, disponibilizar essas informações em tempo real e permitir que o usuário controle e configure remotamente os alertas físicos do dispositivo.

## Descrição do Produto (Como funciona)

O WallAce usa um dev kit ESP32 conectado à rede Wi-Fi. Na camada de percepção, um sensor infravermelho de obstáculo emite luz IR e mede o reflexo: quando um objeto entra no alcance, ajustado no trimpot do módulo, a saída `OUT` vai para `LOW`. Um LED e um buzzer ativo dão o retorno visual e sonoro, e um display OLED SSD1306 opcional mostra o estado do sensor, da conexão e dos atuadores.

- Edge/Borda: o ESP32 lê o sensor continuamente. Ao detectar uma aproximação, registra o evento, aciona o LED e o buzzer conforme o modo e a configuração recebidos e envia a detecção ao servidor pela rede Wi-Fi. Sem rede, o alarme local continua funcionando e até 32 detecções ficam em fila para envio posterior. Atuadores e modo de operação são alterados remotamente, sem reprogramar o ESP32.
- Nuvem/Aplicação: o backend em Go recebe os eventos do ESP32, grava o histórico no PostgreSQL e distribui detecções e mudanças de estado ao dashboard por WebSocket. O frontend em React e TypeScript, disponível em português e inglês, exibe os dispositivos, o histórico e o estado do alarme. Pelo dashboard, o usuário liga ou desliga o LED e o buzzer, escolhe o modo de operação, rearma o alarme e limpa o histórico de cada dispositivo.

<img width="669" height="518" alt="image" src="https://github.com/user-attachments/assets/e7d5ecc3-24f2-4bd4-b088-9cb4fad7cf0e" />

## Protótipo ESP32

Caio Ricarte Loyer e Murilo Toledo mantêm o firmware e o protótipo. A montagem de bancada usa um sensor infravermelho de obstáculo, um buzzer ativo, um LED e um display OLED SSD1306 opcional.

| Componente                     | Ligação no ESP32  |
| ------------------------------ | ----------------- |
| Sensor IR de obstáculo (`OUT`) | GPIO 27           |
| Buzzer ativo                   | GPIO 25           |
| LED (resistor de 220 Ω)        | GPIO 26           |
| OLED SSD1306 (`SDA`/`SCL`)     | GPIO 21 / GPIO 22 |

O firmware fica em `firmware/wallace/`, que é uma pasta de sketch do Arduino IDE e também é compilada pelo PlatformIO. O protótipo atual liga o LED e o buzzer em nível baixo, com o positivo em `3V3`; nesse caso, use o ambiente `esp32dev-prototype` no PlatformIO ou ajuste `LedActiveHigh`, `BuzzerActiveHigh` e `BuzzerOpenDrain` em `HardwareConfig.h` no Arduino IDE. O [guia do firmware](firmware/README.md) traz a ligação completa, a configuração de Wi-Fi e API, a gravação e os testes de bancada.

O firmware usa as rotas de dispositivo do [contrato OpenAPI](docs/api.yaml). O [guia de integração da API](docs/api.md) explica o roteamento local.

## Modos de Operação

O modo é escolhido por dispositivo no dashboard e salvo na memória flash do ESP32, que o restaura ao reiniciar.

- **Normal:** cada aproximação gera uma detecção e um alerta de 1 segundo nos atuadores habilitados. Uma nova detecção durante o alerta reinicia o tempo. O sensor só rearma depois de ficar livre por pelo menos 50 ms.
- **Detecção constante:** o alarme arma em silêncio. Na primeira aproximação, o buzzer pulsa (200 ms ligado, 200 ms desligado), mesmo que esteja desligado no modo Normal, e o LED fica aceso se habilitado. Enquanto o alarme estiver ativo, o ESP32 envia uma atualização `alarm_active` a cada 5 segundos. O alarme só para com **Rearmar alarme** ou com a volta ao modo Normal. Depois do rearme, o sensor precisa ficar livre antes de aceitar uma nova aproximação.

**Limpar histórico** apaga as detecções do dispositivo sem alterar o estado do alarme.

## Como as Partes se Conectam

| Parte                               | Responsabilidade                                                                              | Comunicação                                             |
| ----------------------------------- | --------------------------------------------------------------------------------------------- | ------------------------------------------------------- |
| ESP32 e firmware                    | Ler o sensor, acionar LED/buzzer conforme modo e configuração e informar o estado do alarme   | Requisições HTTP para a API pela rede Wi-Fi             |
| API Go (`api/`)                     | Validar o token, registrar dados, enfileirar rearmes e distribuir detecções e estado          | HTTP, SQL e WebSocket                                   |
| PostgreSQL                          | Guardar dispositivos, configurações, modo, estado do alarme, último heartbeat e histórico     | Acessado pela API dentro da rede do Compose             |
| Dashboard React/TypeScript (`web/`) | Exibir dispositivos, histórico e alarme; ajustar atuadores e modo; rearmar e limpar histórico | HTTP para consultas/alterações e WebSocket para eventos |
| Caddy                               | Servir o dashboard e encaminhar `/api/*`, `/ws/*` e `/docs` para a API                        | Entrada do navegador na porta `5173`                    |

```mermaid
flowchart LR
    Sensor[Sensor IR de obstáculo] --> ESP[ESP32 / firmware]
    ESP --> Atuadores[LED e buzzer]
    ESP <-->|HTTP via Wi-Fi| API[API Go]
    Browser[Dashboard no navegador] <-->|HTTP e WebSocket| Caddy[Caddy]
    Caddy <-->|HTTP e WebSocket| API
    API <-->|SQL| DB[(PostgreSQL)]
```

O Compose executa API, dashboard/Caddy e banco. O firmware fica em `firmware/` e é gravado no ESP32 pelo Arduino IDE ou pelo PlatformIO.

### Fluxo de uma detecção

1. Um objeto entra no alcance do sensor; o firmware aciona LED e buzzer conforme o modo e a última configuração recebida.
2. O ESP32 envia `POST /api/devices/{device_id}/detections` com o instante da detecção em segundos Unix. No modo Detecção constante, as atualizações periódicas usam a mesma rota com `"kind": "alarm_active"`.
3. A API grava a detecção no PostgreSQL e publica uma mensagem WebSocket para os dashboards conectados.
4. O dashboard usa o `device_id` da mensagem para atualizar o feed do dispositivo. O histórico persistido é consultado por HTTP em `GET /api/devices/{device_id}/detections`.

### Configuração e presença do dispositivo

Ao mudar um toggle ou o modo, o dashboard envia `PUT /api/devices/{device_id}/config`. A API salva os valores, e o ESP32 os busca com `GET` na mesma rota a cada **4 segundos**. Por isso, a mudança pode levar alguns segundos para chegar ao hardware. O rearme segue o mesmo caminho: o dashboard envia `POST /api/devices/{device_id}/alarm/rearm`, a API avança a revisão do alarme e o ESP32 aplica o comando na próxima consulta.

O ESP32 envia `POST /api/devices/{device_id}/heartbeat` a cada **20 segundos** e também imediatamente quando o estado do alarme ou a revisão aplicada mudam; o corpo informa `alarm_active` e `alarm_revision`. A API considera o dispositivo online quando o último heartbeat tem até **60 segundos**. O dashboard consulta a lista de dispositivos a cada **5 segundos** e também recebe pelo WebSocket as mensagens `detection`, `detections_cleared` e `device_state`.

## Subindo e Acessando a Stack

Se precisar personalizar a configuração local, crie um `.env` a partir de `.env.example`. Na raiz do repositório, execute:

```sh
docker compose up --build
```

| Acesso                            | Endereço                                  |
| --------------------------------- | ----------------------------------------- |
| Dashboard                         | <http://localhost:5173>                   |
| Swagger pelo Caddy                | <http://localhost:5173/docs>              |
| Swagger diretamente na API        | <http://localhost:8080/docs>              |
| Contrato OpenAPI servido pela API | <http://localhost:8080/docs/openapi.yaml> |
| API para o ESP32                  | `http://<IP-do-computador-na-rede>:8080`  |

No navegador do computador que executa a stack, `localhost` aponta para esse computador. No ESP32 ou em outro computador, use o IP da máquina que executa o Compose. Os nomes `api` e `db` são endereços internos da rede Docker.

Para encerrar, use `docker compose down`. O volume do PostgreSQL preserva os dados entre reinicializações da stack.

### Acesso e autenticação

Não há cadastro de usuário nem login com senha. As rotas `/api/devices` usam um token compartilhado: `Authorization: Bearer <API_TOKEN>`.

No Swagger, clique em **Authorize**, informe somente o token, confirme **Authorize** no diálogo e feche-o. O padrão local é `dev-token`, salvo alteração de `API_TOKEN` no `.env`. O Swagger adiciona `Bearer` ao cabeçalho; um `401` indica token ausente ou incorreto.

O dashboard recebe o mesmo token como `VITE_API_TOKEN` durante o build feito pelo Compose. Depois de alterar `API_TOKEN`, execute novamente `docker compose up --build` para reconstruir o dashboard e atualizar a API; ajuste também o token no firmware. Os endpoints de health e o WebSocket estão abertos na implementação atual.

## WebSocket: Eventos em Tempo Real

O navegador abre uma conexão em `/ws/dashboard`. Ela permanece aberta para a API enviar detecções e mudanças de estado, sem precisar consultar repetidamente se há novos eventos. Todos os dashboards conectados recebem eventos de todos os dispositivos; cada mensagem contém o `device_id` para identificar o sensor.

- Pelo Caddy: `ws://localhost:5173/ws/dashboard`.
- Diretamente na API: `ws://localhost:8080/ws/dashboard`.
- Quando a aplicação estiver atrás de HTTPS, use `wss://` no mesmo host.
- O ESP32 usa HTTP; não precisa abrir WebSocket.
- A conexão atual não exige token e as mensagens enviadas pelo cliente não executam comandos na API.

Há três tipos de mensagem: `detection` (nova detecção ou atualização `alarm_active`), `detections_cleared` (histórico apagado) e `device_state` (alarme reportado ou rearme aceito). Exemplo de detecção:

```json
{
  "type": "detection",
  "device_id": "A4:CF:12:34:56:78",
  "id": "47cab92e-52eb-4603-b071-d6b073eb83a9",
  "kind": "detection",
  "ts": 1732300000
}
```

Para observar o fluxo, abra o console do navegador no dashboard ou no Swagger local e execute:

```js
const protocol = window.location.protocol === "https:" ? "wss:" : "ws:";
const socket = new WebSocket(
  `${protocol}//${window.location.host}/ws/dashboard`,
);
socket.addEventListener("message", (event) =>
  console.log(JSON.parse(event.data)),
);
socket.addEventListener("close", () => console.log("WebSocket desconectado"));
```

Com a conexão aberta, envie uma detecção pela operação `POST /api/devices/{device_id}/detections` no Swagger, após autorizar o token. A mensagem aparecerá no console e o evento ficará no histórico. Ao terminar a observação, execute `socket.close()`.

A entrega pelo WebSocket não tem confirmação nem replay: mensagens podem se perder durante uma desconexão. O dashboard reconecta sozinho e recarrega o histórico do dispositivo selecionado. Para recuperar o histórico persistido, consulte `GET /api/devices/{device_id}/detections`, usando `limit` e `offset`.

O contrato das mensagens está na extensão `x-websockets` do [OpenAPI](docs/api.yaml). O Swagger tem uma seção explicativa para o WebSocket; os botões **Execute** das operações HTTP não abrem essa conexão.
