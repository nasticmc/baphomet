// Leaves TLS out of the firmware. Everything here is plain HTTP and plain MQTT, but ESP-IDF's MQTT client always
// links its TLS transport, and with it all of mbedTLS's SSL and certificate code. These stand in for the
// functions of ESP-IDF's esp_tls_mbedtls.c which esp_tls.c calls, so the linker has no use for that file.
// Should anything ask for a TLS connection, it fails to connect.
#if defined(ESP_PLATFORM) && defined(FARSCAPE_WEB)

#include <esp_idf_version.h>

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 0, 0)

#include <esp_tls.h>

extern "C" {

esp_err_t esp_create_mbedtls_handle(const char*, size_t, const void*, esp_tls_t*) { return ESP_ERR_NOT_SUPPORTED; }
int esp_mbedtls_handshake(esp_tls_t*, const esp_tls_cfg_t*) { return -1; }
ssize_t esp_mbedtls_read(esp_tls_t*, char*, size_t) { return -1; }
ssize_t esp_mbedtls_write(esp_tls_t*, const char*, size_t) { return -1; }
ssize_t esp_mbedtls_get_bytes_avail(esp_tls_t*) { return -1; }
void esp_mbedtls_conn_delete(esp_tls_t*) { }
int esp_mbedtls_server_session_create(esp_tls_cfg_server_t*, int, esp_tls_t*) { return -1; }
void esp_mbedtls_server_session_delete(esp_tls_t*) { }
esp_err_t esp_mbedtls_init_global_ca_store(void) { return ESP_ERR_NOT_SUPPORTED; }
esp_err_t esp_mbedtls_set_global_ca_store(const unsigned char*, const unsigned int) { return ESP_ERR_NOT_SUPPORTED; }
mbedtls_x509_crt* esp_mbedtls_get_global_ca_store(void) { return NULL; }
void esp_mbedtls_free_global_ca_store(void) { }

}

#endif
#endif
