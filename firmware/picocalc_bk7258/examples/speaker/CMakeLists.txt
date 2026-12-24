armino_component_register(
    SRCS "bk_port.c" "picocalc.c" "pc_mic.c" "pc_speaker.c" "speaker_demo.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bk_init bk_cli
)
file(COPY ${CMAKE_CURRENT_LIST_DIR}/../.it.csv DESTINATION ${CMAKE_BINARY_DIR}/)
