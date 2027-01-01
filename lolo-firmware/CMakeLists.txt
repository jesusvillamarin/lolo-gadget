cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lolo)
# Las animaciones van en su propia particion y se graban junto con la app.
partition_table_get_partition_info(anim_offset "--partition-name anim" "offset")
esptool_py_flash_to_partition(flash "anim" "${CMAKE_SOURCE_DIR}/assets/anim.bin")
