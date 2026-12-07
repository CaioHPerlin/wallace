package http

import (
	"embed"
	"io"
	"log"
	nethttp "net/http"
	"os"

	"github.com/go-chi/chi/v5"
)

//go:embed swagger.html swagger-ui/swagger-ui.css swagger-ui/swagger-ui-bundle.js
var swaggerUI embed.FS

type DocsHandler struct {
	openAPISpecPath string
}

func NewDocsHandler(openAPISpecPath string) *DocsHandler {
	return &DocsHandler{openAPISpecPath: openAPISpecPath}
}

func (h *DocsHandler) Register(r chi.Router) {
	r.Get("/docs", h.serveEmbedded("swagger.html", "text/html; charset=utf-8", false))
	r.Get("/docs/", h.serveEmbedded("swagger.html", "text/html; charset=utf-8", false))
	r.Get("/docs/swagger-ui.css", h.serveEmbedded("swagger-ui/swagger-ui.css", "text/css; charset=utf-8", true))
	r.Get("/docs/swagger-ui-bundle.js", h.serveEmbedded("swagger-ui/swagger-ui-bundle.js", "text/javascript; charset=utf-8", true))
	r.Get("/docs/openapi.yaml", h.serveSpec)
}

func (h *DocsHandler) serveEmbedded(name, contentType string, cache bool) nethttp.HandlerFunc {
	return func(w nethttp.ResponseWriter, _ *nethttp.Request) {
		content, err := swaggerUI.ReadFile(name)
		if err != nil {
			log.Printf("read %s: %v", name, err)
			nethttp.Error(w, "documentation unavailable", nethttp.StatusInternalServerError)
			return
		}

		w.Header().Set("Content-Type", contentType)
		if cache {
			w.Header().Set("Cache-Control", "public, max-age=86400")
		}
		_, _ = w.Write(content)
	}
}

func (h *DocsHandler) serveSpec(w nethttp.ResponseWriter, _ *nethttp.Request) {
	spec, err := os.Open(h.openAPISpecPath)
	if err != nil {
		log.Printf("open OpenAPI spec: %v", err)
		nethttp.Error(w, "documentation unavailable", nethttp.StatusInternalServerError)
		return
	}
	defer spec.Close()

	w.Header().Set("Content-Type", "application/yaml; charset=utf-8")
	if _, err := io.Copy(w, spec); err != nil {
		log.Printf("write OpenAPI spec: %v", err)
	}
}
