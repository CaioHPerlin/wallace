package http

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	nethttp "net/http"
	"net/http/httptest"
)

func TestDocsRoutes(t *testing.T) {
	specPath := filepath.Join(t.TempDir(), "api.yaml")
	const spec = "openapi: 3.1.0\ninfo:\n  title: WallAce API\n"
	if err := os.WriteFile(specPath, []byte(spec), 0o600); err != nil {
		t.Fatalf("write spec: %v", err)
	}

	router := NewRouter(Dependencies{
		Pinger:          fakePinger{},
		Store:           &fakeStore{},
		Token:           testToken,
		Notifier:        &fakeNotifier{},
		Hub:             NewHub(),
		OpenAPISpecPath: specPath,
	})

	uiResponse := httptest.NewRecorder()
	uiRequest := httptest.NewRequest(nethttp.MethodGet, "/docs", nil)
	router.ServeHTTP(uiResponse, uiRequest)
	if uiResponse.Code != nethttp.StatusOK {
		t.Fatalf("Swagger UI status = %d, want %d", uiResponse.Code, nethttp.StatusOK)
	}
	if contentType := uiResponse.Header().Get("Content-Type"); !strings.HasPrefix(contentType, "text/html") {
		t.Fatalf("Swagger UI content type = %q, want text/html", contentType)
	}
	if !strings.Contains(uiResponse.Body.String(), `url: "/docs/openapi.yaml"`) {
		t.Fatal("Swagger UI does not reference the OpenAPI endpoint")
	}
	if strings.Contains(uiResponse.Body.String(), "unpkg") {
		t.Fatal("Swagger UI should not depend on unpkg")
	}

	for _, asset := range []struct {
		path        string
		contentType string
	}{
		{"/docs/swagger-ui.css", "text/css"},
		{"/docs/swagger-ui-bundle.js", "text/javascript"},
	} {
		response := httptest.NewRecorder()
		request := httptest.NewRequest(nethttp.MethodGet, asset.path, nil)
		router.ServeHTTP(response, request)
		if response.Code != nethttp.StatusOK {
			t.Fatalf("%s status = %d, want %d", asset.path, response.Code, nethttp.StatusOK)
		}
		if contentType := response.Header().Get("Content-Type"); !strings.HasPrefix(contentType, asset.contentType) {
			t.Fatalf("%s content type = %q, want %s", asset.path, contentType, asset.contentType)
		}
		if response.Body.Len() == 0 {
			t.Fatalf("%s returned an empty body", asset.path)
		}
	}

	specResponse := httptest.NewRecorder()
	specRequest := httptest.NewRequest(nethttp.MethodGet, "/docs/openapi.yaml", nil)
	router.ServeHTTP(specResponse, specRequest)
	if specResponse.Code != nethttp.StatusOK {
		t.Fatalf("OpenAPI spec status = %d, want %d", specResponse.Code, nethttp.StatusOK)
	}
	if contentType := specResponse.Header().Get("Content-Type"); !strings.HasPrefix(contentType, "application/yaml") {
		t.Fatalf("OpenAPI spec content type = %q, want application/yaml", contentType)
	}
	if specResponse.Body.String() != spec {
		t.Fatalf("OpenAPI spec = %q, want %q", specResponse.Body.String(), spec)
	}
}
