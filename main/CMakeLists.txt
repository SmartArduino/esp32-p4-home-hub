idf_component_register(
    SRCS "main.c" "core.c" "hub.c" "net.c" "ui.c" "web.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "web/index.html"
    PRIV_REQUIRES esp_board_manager gen_bmgr_codes gc4023 p4_wireless
                  esp_wifi esp_netif esp_event nvs_flash esp_timer json
                  esp_http_server mqtt)
