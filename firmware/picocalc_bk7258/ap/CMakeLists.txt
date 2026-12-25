armino_component_register(
    SRCS "bk_port.c" "picocalc.c" "storage.c" "demo.c" "board.c" "audio.c" "radio.c" "ble.c" "speaker.c"
         "bench.c" "diagnostic.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bk_init bk_cli
)
file(COPY ${CMAKE_CURRENT_LIST_DIR}/../.it.csv DESTINATION ${CMAKE_BINARY_DIR}/)
