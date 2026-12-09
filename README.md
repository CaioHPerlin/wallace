# WallAce

### Produto: Sistema de Alarmes Remotamente Configurável

### Integrantes: Caio Hygino Perlin, Caio Ricarte Loyer e Murilo Toledo

## Objetivo do Projeto

Criar um sistema IoT de detecção e monitoramento de movimento utilizando um ESP32 e um sensor PIR, permitindo o acompanhamento das detecções em tempo real por meio de um dashboard web e o controle remoto dos feedbacks físicos do dispositivo.

## A Necessidade (Por que construir?)

Ambientes residenciais, comerciais ou institucionais podem necessitar de uma forma simples de identificar movimentações e acompanhar esses eventos remotamente. Soluções tradicionais de monitoramento podem ser mais complexas, caras ou pouco flexíveis para projetos de pequeno porte. O WallAce busca oferecer uma alternativa simples e conectada, capaz de registrar detecções de movimento, disponibilizar essas informações em tempo real e permitir que o usuário controle e configure remotamente os alertas físicos do dispositivo.

## Descrição do Produto (Como vai funcionar)

O WallAce utilizará um dev kit ESP32 conectado à rede Wi-Fi. Na camada de percepção, será utilizado um sensor PIR, responsável por detectar movimentações no ambiente. O dispositivo também contará com um LED e um buzzer como atuadores para fornecer feedback visual e sonoro sempre que uma movimentação for identificada.

- Edge/Borda: O ESP32 realizará continuamente a leitura do sensor PIR. Ao detectar movimento, o dispositivo registrará o evento, poderá acionar localmente o LED e o buzzer e enviará a detecção ao servidor através da rede Wi-Fi. O funcionamento dos atuadores poderá ser habilitado ou desabilitado remotamente pelo usuário, sem necessidade de reprogramar o ESP32.
- Nuvem/Aplicação: O backend será desenvolvido em Go e ficará responsável por receber os eventos enviados pelo ESP32 e distribuí-los em tempo real para o dashboard. A comunicação entre o servidor e a interface web será realizada por WebSocket. O frontend, desenvolvido em TypeScript, exibirá as detecções recentes e manterá um histórico dos eventos registrados. Pelo dashboard, o usuário também poderá habilitar ou desabilitar remotamente o buzzer e o LED, e o servidor enviará essas configurações de volta ao ESP32.

<img width="669" height="518" alt="image" src="https://github.com/user-attachments/assets/e7d5ecc3-24f2-4bd4-b088-9cb4fad7cf0e" />

## ESP32 Prototype

Caio Ricarte Loyer and Murilo Toledo maintain the firmware and prototype. The bench build uses an HC-SR501 PIR sensor, a passive buzzer, an LED, and an optional SSD1306 OLED. The [firmware guide](firmware/README.md) has the pin assignments, PlatformIO commands, Wi-Fi and API settings, and bench tests.

The firmware uses the device routes in the [OpenAPI contract](docs/api.yaml). See the [API integration guide](docs/api.md) for local routing.

## Como as Partes se Conectam

| Parte                               | Responsabilidade                                                               | Comunicação                                                     |
| ----------------------------------- | ------------------------------------------------------------------------------ | --------------------------------------------------------------- |
| ESP32 e firmware                    | Ler o PIR e acionar LED/buzzer conforme a configuração                         | Requisições HTTP para a API pela rede Wi-Fi                     |
| API Go (`api/`)                     | Validar o token, registrar dados e distribuir novas detecções                  | HTTP, SQL e WebSocket                                           |
| PostgreSQL                          | Guardar dispositivos, configurações, último heartbeat e histórico de detecções | Acessado pela API dentro da rede do Compose                     |
| Dashboard React/TypeScript (`web/`) | Exibir dispositivos e histórico e permitir ajustes dos atuadores               | HTTP para consultas/alterações e WebSocket para novas detecções |
| Caddy                               | Servir o dashboard e encaminhar `/api/*`, `/ws/*` e `/docs` para a API         | Entrada do navegador na porta `5173`                            |

![Arquitetura do WallAce](docs/diagrams/arquitetura.svg)

> Para slides e apresentações, os diagramas em alta resolução (`1920 px`) também estão disponíveis em [`docs/diagrams/`](docs/diagrams/): [`arquitetura.png`](docs/diagrams/arquitetura.png), [`banco-de-dados.png`](docs/diagrams/banco-de-dados.png), [`comunicacao-autenticacao.png`](docs/diagrams/comunicacao-autenticacao.png), [`rede-com-e-sem-wifi.png`](docs/diagrams/rede-com-e-sem-wifi.png) e [`ciclo-deteccao-comando.png`](docs/diagrams/ciclo-deteccao-comando.png).

O Compose executa API, dashboard/Caddy e banco. O firmware é desenvolvido e gravado separadamente no ESP32.

### Fluxo de uma detecção

![Ciclo de detecção e controle remoto](docs/diagrams/ciclo-deteccao-comando.svg)

1. O PIR detecta movimento; o firmware decide se aciona LED e buzzer usando a última configuração recebida.
2. O ESP32 envia `POST /api/devices/{device_id}/detections` com o instante da detecção em segundos Unix.
3. A API grava a detecção no PostgreSQL e publica uma mensagem WebSocket para os dashboards conectados.
4. O dashboard usa o `device_id` da mensagem para atualizar o feed do dispositivo. O histórico persistido é consultado por HTTP em `GET /api/devices/{device_id}/detections`.

### Configuração e presença do dispositivo

Ao mudar um toggle, o dashboard envia `PUT /api/devices/{device_id}/config`. A API salva os valores, e o ESP32 os busca com `GET` na mesma rota a cada **3–5 segundos**. Por isso, a mudança pode levar alguns segundos para chegar ao hardware.

O ESP32 deve enviar `POST /api/devices/{device_id}/heartbeat` a cada **15–30 segundos**. A API considera o dispositivo online quando o último heartbeat tem até **60 segundos**. O dashboard consulta a lista de dispositivos a cada **5 segundos**, atualizando presença e configurações. Atualmente, o WebSocket transmite apenas detecções.

### Banco de dados

![Modelo de banco de dados](docs/diagrams/banco-de-dados.svg)

O PostgreSQL armazena os dispositivos na tabela `devices` (identificados pelo MAC de fábrica do ESP32) e o histórico de eventos em `detections` (relação `1:N` com `ON DELETE CASCADE`).

## Configuração do Zero em Qualquer PC

O firmware já compilado e gravado no ESP32 lê as credenciais de rede e o endereço da API diretamente do **portal de configuração** salvo na memória flash. Por isso, não é necessário recompilar nem regravar a placa para rodar o WallAce em outro computador ou em outra rede.

### 1. Pré-requisitos

- **Git** instalado para clonar o repositório.
- **Docker Desktop** (Windows ou macOS) ou **Docker Engine + plugin Docker Compose** (Linux) em execução.
- **`make`** (opcional, disponível nativamente no Linux e macOS; no Windows, use diretamente os comandos `docker compose` no PowerShell indicados abaixo).
- **ESP32 já gravado** alimentado por cabo USB, carregador de parede ou power bank (não precisa de drivers nem de conexão USB de dados para operar).
- **Um celular** (para configurar o ESP32 pelo portal Wi-Fi e, opcionalmente, criar um hotspot).
- *PlatformIO* só é necessário se você precisar recompilar ou regravar o firmware (veja [firmware/README.md](firmware/README.md)).

### 2. Obter o código

```sh
git clone https://github.com/CaioHPerlin/wallace.git
cd wallace
```

Opcionalmente, crie um `.env` a partir de `.env.example` para personalizar banco e token:

```sh
cp .env.example .env
```

> **Importante:** Se alterar `API_TOKEN` no `.env` (o padrão é `dev-token`), informe exatamente o mesmo token no portal de configuração do ESP32 e reconstrua os containers para atualizar o dashboard.

### 3. Subir a stack (API, dashboard e banco)

Na primeira execução é necessário acesso à internet para baixar as imagens Docker, módulos Go e pacotes npm. Na raiz do repositório:

- **Linux / macOS (com `make`):**
  ```sh
  make up
  ```
- **Windows (PowerShell) ou sem `make`:**
  ```sh
  docker compose up --build -d
  ```

Verifique se a API responde em <http://localhost:8080/api/health/ready> (deve retornar `200 OK`).

| Acesso                            | Endereço                                  |
| --------------------------------- | ----------------------------------------- |
| Dashboard (neste PC)              | <http://localhost:5173>                   |
| Dashboard (pelo celular na rede)  | `http://<IP-do-PC>:5173`                  |
| Swagger pelo Caddy                | <http://localhost:5173/docs>              |
| Swagger diretamente na API        | <http://localhost:8080/docs>              |
| Contrato OpenAPI servido pela API | <http://localhost:8080/docs/openapi.yaml> |
| API para o ESP32                  | `http://<IP-do-PC>:8080`                  |

No navegador do computador que executa a stack, `localhost` aponta para esse computador. No ESP32 ou no celular, use o IP do computador na rede local. Os nomes `api` e `db` são endereços internos da rede Docker.

Para encerrar a stack preservando os dados do PostgreSQL:

```sh
make down
# ou sem make:
docker compose down
```

### 4. Descobrir o IP do PC e liberar o firewall

Descubra o endereço IPv4 da interface de rede do computador (Wi-Fi ou cabo) conectada à mesma rede do ESP32:

- **Com `make` (Linux / macOS):** `make ip`
- **Linux:** `ip -4 route get 1.1.1.1` (campo após `src`)
- **macOS:** `ipconfig getifaddr en0`
- **Windows (PowerShell):** `ipconfig` (procure `Endereço IPv4` do adaptador Wi-Fi ou Ethernet ativo)

Garanta que o firewall do sistema operacional permita conexões de entrada na porta TCP **8080** (para o ESP32) e, se for abrir o dashboard pelo celular, também na porta **5173**:

- **Windows:** defina o perfil da rede Wi-Fi como **Rede Privada** e permita o Docker Desktop no Firewall do Windows.
- **Linux (`ufw`):** `sudo ufw allow 8080/tcp` e `sudo ufw allow 5173/tcp`.

**Teste rápido antes de configurar o ESP32:** conecte o celular na mesma rede e abra `http://<IP-do-PC>:8080/api/health/ready` no navegador do celular. Se responder normalmente, o ESP32 também conseguirá alcançar a API.

### 5. Conectar o ESP32 pelo portal de configuração

1. Alimente o ESP32. Se ele ainda não tiver nenhuma rede salva, o portal abre automaticamente na inicialização; caso já tenha configurações antigas, **segure o botão `BOOT` (GPIO 0) por 3 segundos** com a placa ligada até o LED começar a piscar lentamente.
2. No celular, abra as configurações de Wi-Fi e conecte-se à rede aberta **`WallAce-Setup-XXXX`** (não pede senha).
3. A página de configuração deve abrir sozinha. Se não abrir, acesse **`http://192.168.4.1`** no navegador do celular.
   - Se o celular avisar que a rede está *"sem internet"* e perguntar se deseja trocar de rede, **escolha permanecer conectado**.
4. Preencha os campos do formulário:
   - **Wi-Fi network (2.4 GHz):** selecione ou digite o nome (SSID) da rede 2.4 GHz.
   - **Password:** senha da rede (deixe em branco se quiser manter a senha salva anteriormente ao atualizar apenas o IP).
   - **Computer address:** informe o IP do computador obtido no passo 4 (por exemplo, `192.168.0.10`; `http://` e `:8080` são adicionados automaticamente se omitidos).
   - **API token:** `dev-token` (ou o valor definido em `API_TOKEN` no `.env`).
5. Clique em **Save and restart**. O ESP32 reinicia e passa a tentar conexão com a rede informada.

> Se ninguém se conectar ao ponto de acesso por 5 minutos, o portal fecha sozinho e a placa volta a tentar a rede salva anteriormente. As configurações ficam gravadas na flash mesmo após desligar ou regravar a placa.

### 6. Confirmar que está funcionando

- Em até **20 segundos** após conectar ao Wi-Fi, o ESP32 aparece online no dashboard (`http://localhost:5173`) identificado pelo seu endereço MAC.
- Para conferir via linha de comando (Linux/macOS): `make devices`.
- Se o ESP32 estiver no USB do PC, `make monitor` (ou monitor serial em `115200` baud) exibe `Wi-Fi connected: <IP>`.
- Na inicialização, o sensor PIR passa por **60 segundos de aquecimento** antes de aceitar detecções — se quiser testar imediatamente, use o botão de armar na hora pelo dashboard.

### Cenário A — Com Wi-Fi

Use um roteador Wi-Fi comum seguindo estes requisitos:

- **Banda 2.4 GHz** (o ESP32 não suporta redes 5 GHz).
- Segurança **WPA2 pessoal** (ou rede aberta); redes corporativas/universitárias com login por usuário/certificado (**WPA2-Enterprise / eduroam**) ou com página web de autenticação (**captive portal**) não funcionam.
- **Computador e ESP32 na mesma rede local**, sem **isolamento de clientes (client isolation / AP isolation)** no roteador. Redes de visitantes costumam ativar esse isolamento; nesse caso, use o Cenário B.

### Cenário B — Sem Wi-Fi (sem roteador e sem internet)

![Modos de rede com e sem Wi-Fi](docs/diagrams/rede-com-e-sem-wifi.svg)

Quando não houver roteador ou acesso à internet no local (por exemplo, em uma apresentação):

1. **Prepare as imagens Docker com antecedência enquanto tiver internet** executando `docker compose build` (ou `make up` uma vez).
2. **Crie um hotspot no celular em 2.4 GHz:**
   - **Android:** ative o Ponto de Acesso / Roteador Wi-Fi e configure a banda para **2.4 GHz**.
   - **iPhone (iOS):** em *Acesso Pessoal*, ative **Maximizar Compatibilidade** (força 2.4 GHz).
3. **Conecte o computador ao hotspot do celular** e descubra o novo IP do PC (passo 4 — o endereço muda ao trocar de rede).
4. **Suba a stack sem reconstruir as imagens** (não exige internet):
   - **Com `make`:** `make start`
   - **Sem `make` (ou Windows PowerShell):** `docker compose up -d`
5. **Reconfigure o ESP32 pelo portal:** segure `BOOT` por 3 segundos, entre em `WallAce-Setup-XXXX` (`http://192.168.4.1`) e informe o nome/senha do hotspot e o novo IP do computador.

**Alternativa usando o próprio computador como hotspot 2.4 GHz** (dispensa o celular após o setup, desde que a placa Wi-Fi do PC suporte modo AP):

- **Linux (`NetworkManager`):**
  ```sh
  nmcli device wifi hotspot ifname <wlan0> band bg ssid WallAce-Net password <senha>
  ```
  O IP do PC nessa rede costuma ser `10.42.0.1`.
- **Windows:** ative o *Hotspot Móvel* em **2.4 GHz** (o IP do PC costuma ser `192.168.137.1`; o Windows pode exigir uma conexão ativa para compartilhar — se não houver, use o hotspot do celular).

> **Observações do modo offline:** O dashboard, a API e a interface do Swagger (`/docs`) funcionam integralmente sem internet. O relógio do ESP32 sincroniza a data/hora pelo cabeçalho HTTP `Date` das respostas da própria API.

### Cenário C — ESP32 sem nenhuma rede

Se o Wi-Fi cair ou não houver servidor disponível, o ESP32 continua operando localmente de forma autônoma:

- Lê o sensor PIR e aciona LED e buzzer usando a última configuração salva na flash (modo Normal ou Teste, som e temporização).
- Guarda até **32 detecções em fila na memória RAM** com o instante em que ocorreram e tenta reenviá-las a cada 5 segundos (a fila é perdida se a placa reiniciar).
- O dashboard marca o dispositivo como **offline** após **60 segundos** sem heartbeat; assim que a conexão retorna, os eventos enfileirados são enviados automaticamente.

### Problemas comuns

| Sintoma                                | Causa provável e solução                                                                                                        |
| -------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| Dispositivo não aparece no dashboard   | Verifique IP do PC, firewall (porta `8080`), banda `2.4 GHz`, isolamento de clientes no roteador e se o `API_TOKEN` coincide (`401` no monitor serial). |
| Trocou de rede e parou de conectar     | O IP do PC mudou. Segure `BOOT` por 3 s, acesse `http://192.168.4.1` e atualize a rede e o novo IP.                            |
| Portal `WallAce-Setup-XXXX` não abre   | Se já houver uma rede salva, a placa não abre o portal sozinha; segure `BOOT` por 3 s com o ESP32 já ligado até o LED piscar.  |
| Está no Windows e `make` não funciona  | Execute os comandos `docker compose ...` e `ipconfig` diretamente no PowerShell.                                                |
| Placa travada ou comportamento atípico | Conecte via USB e regrave o firmware com `make flash` (ou PlatformIO / Arduino IDE conforme [firmware/README.md](firmware/README.md)). |

### Acesso e autenticação

![Comunicação e autenticação](docs/diagrams/comunicacao-autenticacao.svg)

Não há cadastro de usuário nem login com senha. As rotas `/api/devices` usam um token compartilhado: `Authorization: Bearer <API_TOKEN>`.

No Swagger, clique em **Authorize**, informe somente o token, confirme **Authorize** no diálogo e feche-o. O padrão local é `dev-token`, salvo alteração de `API_TOKEN` no `.env`. O Swagger adiciona `Bearer` ao cabeçalho; um `401` indica token ausente ou incorreto.

O dashboard recebe o mesmo token como `VITE_API_TOKEN` durante o build feito pelo Compose. Depois de alterar `API_TOKEN`, execute novamente `docker compose up --build` para reconstruir o dashboard e atualizar a API; ajuste também o token no firmware. Os endpoints de health e o WebSocket estão abertos na implementação atual.

## WebSocket: Detecções em Tempo Real

O navegador abre uma conexão em `/ws/dashboard`. Ela permanece aberta para a API enviar detecções, sem precisar consultar repetidamente se há novos eventos. Todos os dashboards conectados recebem eventos de todos os dispositivos; cada mensagem contém o `device_id` para identificar o sensor.

- Pelo Caddy: `ws://localhost:5173/ws/dashboard`.
- Diretamente na API: `ws://localhost:8080/ws/dashboard`.
- Quando a aplicação estiver atrás de HTTPS, use `wss://` no mesmo host.
- O ESP32 usa HTTP; não precisa abrir WebSocket.
- A conexão atual não exige token e as mensagens enviadas pelo cliente não executam comandos na API.

Exemplo de mensagem enviada pela API:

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

WebSocket delivery is best effort. The dashboard reconnects and refreshes the selected device's history. Clients can retrieve persisted history with `GET /api/devices/{device_id}/detections` using `limit` and `offset`.

O contrato das mensagens está na extensão `x-websockets` do [OpenAPI](docs/api.yaml). O Swagger tem uma seção explicativa para o WebSocket; os botões **Execute** das operações HTTP não abrem essa conexão.
