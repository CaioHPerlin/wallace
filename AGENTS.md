# Repository Guidelines

## Language

Use English for all repository content: source code, identifiers, comments, documentation, user interface text, commit messages, and pull requests. Keep conversations outside the repository in the language preferred by the people involved. Write commit messages in English using a concise Conventional Commit prefix, for example `feat: add API readiness check`.

## Project Structure

- `api/cmd/server/` is the API composition root; `api/internal/` owns configuration, persistence, HTTP handlers, and server lifecycle.
- `api/` contains the Go service and its tests.
- `web/` contains the React and TypeScript dashboard, built with Vite and served by Caddy.
- `firmware/` contains the ESP32 sketch, its PlatformIO project, and native tests.
- `scripts/` contains the shell helpers behind the `Makefile`.
- `docs/` contains the HTTP API contract and integration guidance.
- `compose.yml` runs the API, dashboard, and PostgreSQL for local development.

Keep API behavior and its contract aligned. Update `docs/api.yaml` when endpoint paths or payloads change, and link firmware contributors to that contract.

## Development Commands

The root `Makefile` wraps the common workflows; `make` lists every target.

- `make up` builds and starts the stack in the background, waits for `/api/health/ready`, and prints the dashboard and ESP32 API URLs. `make down`, `make logs`, and `make ps` control it.
- `make wifi` writes the ignored `firmware/wallace/secrets.h` from the Wi-Fi SSID and password, this computer's LAN IP (`make ip`, override with `API_HOST=`), and `API_TOKEN` from `.env`. Rerun it after changing networks.
- `make esp` builds, uploads, and monitors the firmware. `make fw-build`, `make flash`, and `make monitor` run each step. Select the PlatformIO environment with `ENV=` (default `esp32dev-pir-passive`, the PIR and passive buzzer build) and the serial port with `PORT=`.
- `make demo` runs `up`, `wifi`, and `esp` in order.
- `make test` runs the Go, firmware native, and dashboard tests and builds the dashboard; `make lint` runs `gofmt`, `go vet`, ESLint, and the Prettier check.
- `make devices` lists the devices the API knows; `make doctor` checks tools, configuration, the serial port, and the API.

The underlying commands:

- `docker compose up --build` builds and starts the local stack.
- `docker compose down` stops the stack while preserving database data.
- `cd api && go test ./...` runs Go tests; `go vet ./...` checks common issues.
- `cd web && npm install && npm run dev` starts the dashboard for frontend work.
- `cd web && npm run lint` checks TypeScript and JavaScript; `npm run format:check` checks formatting and `npm run format` applies Prettier.

## Style and Testing

Run `gofmt` on Go files. Use two spaces in TypeScript, React, JSON, and YAML; keep names descriptive and JSON fields in `snake_case`. Write comments only for non-obvious rationale, invariants, side effects, or contracts; avoid comments that restate names, signatures, or visible code. Put Go tests beside the code in `*_test.go` files. Cover health behavior and database failures in API tests; add dashboard tests when interactive behavior is introduced.

## Pull Requests and Configuration

Describe the change, its validation, and any linked issue in each pull request. Include screenshots for visible dashboard changes. Keep credentials in an untracked `.env` file based on `.env.example`; never commit secrets. Local Compose credentials are for development only.

## Agent skills

### Issue tracker

Issues and specs are tracked as local Markdown under `.scratch/<feature>/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Use the default triage labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, and `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

This is a single-context repo. Read the root `GLOSSARY.md` and relevant records in `docs/adr/` for domain work. See `docs/agents/domain.md`.
