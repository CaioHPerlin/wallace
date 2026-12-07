# Shortcuts for the WallAce stack, firmware, and checks. Run `make help` for the list.

ENV ?= esp32dev-pir-passive
PORT ?=
API_URL ?= http://localhost:8080
API_TOKEN ?= $(or $(shell sed -n 's/^API_TOKEN=//p' .env 2>/dev/null),dev-token)

PIO := pio
UPLOAD_PORT := $(if $(PORT),--upload-port $(PORT))
MONITOR_PORT := $(if $(PORT),--port $(PORT))

export API_URL API_TOKEN PORT

.DEFAULT_GOAL := help
.PHONY: help update up down logs ps ip wifi fw-build flash monitor fw-test esp \
	test lint devices doctor demo

help: ## Show this list
	@awk 'BEGIN { FS = ":.*## " } /^[a-z-]+:.*## / { printf "  %-10s %s\n", $$1, $$2 }' $(MAKEFILE_LIST)
	@echo
	@echo "Variables: ENV=$(ENV) PORT=$(or $(PORT),auto) API_HOST=<LAN IP> SSID=... PASSWORD=..."

update: ## Fetch all branches and fast-forward the current one
	git fetch --all --prune
	git pull --ff-only

up: ## Build and start the stack, then wait for the API
	docker compose up --build -d
	@printf 'Waiting for the API'
	@for attempt in $$(seq 60); do \
		if curl -fsS --max-time 2 $(API_URL)/api/health/ready >/dev/null 2>&1; then echo ' ready.'; break; fi; \
		if [ "$$attempt" = 60 ]; then echo ' timed out. Run make logs.'; exit 1; fi; \
		printf '.'; sleep 1; \
	done
	@echo "Dashboard:   http://localhost:5173"
	@echo "Swagger:     http://localhost:5173/docs"
	@echo "API (ESP32): http://$$(scripts/lan-ip.sh 2>/dev/null || echo '<LAN IP>'):8080"

down: ## Stop the stack and keep the database
	docker compose down

logs: ## Follow the stack logs
	docker compose logs -f --tail=100

ps: ## Show the stack containers
	docker compose ps

ip: ## Show this computer's LAN IP address
	@scripts/lan-ip.sh

wifi: ## Write firmware/wallace/secrets.h (prompts for SSID and password)
	@scripts/wifi-secrets.sh

fw-build: ## Build the firmware for ENV
	$(PIO) run -d firmware -e $(ENV)

flash: ## Build and upload the firmware for ENV
	$(PIO) run -d firmware -e $(ENV) -t upload $(UPLOAD_PORT)

monitor: ## Open the serial monitor (Ctrl+C to quit)
	$(PIO) device monitor -d firmware -e $(ENV) $(MONITOR_PORT)

fw-test: ## Run the firmware unit tests on this computer
	$(PIO) test -d firmware -e native

esp: fw-build flash monitor ## Build, upload, and monitor the firmware

web/node_modules: web/package-lock.json
	cd web && npm ci
	@touch $@

test: fw-test web/node_modules ## Run the API, firmware, and dashboard tests
	cd api && go test ./...
	cd web && npm run build && npm test

lint: web/node_modules ## Check formatting and common mistakes in Go and the dashboard
	@unformatted=$$(gofmt -l api); \
		if [ -n "$$unformatted" ]; then echo "gofmt needed:"; echo "$$unformatted"; exit 1; fi
	cd api && go vet ./...
	cd web && npm run lint && npm run format:check

devices: ## List the devices registered in the API
	@curl -fsS -H "Authorization: Bearer $(API_TOKEN)" $(API_URL)/api/devices \
		| { python3 -m json.tool 2>/dev/null || cat; }

doctor: ## Check tools, configuration, serial port, and API
	@scripts/doctor.sh

demo: up wifi esp ## Start the stack, configure Wi-Fi, and flash the ESP32
