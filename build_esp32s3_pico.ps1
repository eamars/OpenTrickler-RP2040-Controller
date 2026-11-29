# The ESP32-S3-Pico's image (ADR-007) into build_esp32s3\, by ESP-IDF (configure_idf.ps1; -ToolsPath as it takes).
# Configured afresh each time, so the image carries this commit's version, as the Pico builds do.
param([string]$ToolsPath = "")

. .\configure_idf.ps1 -ToolsPath $ToolsPath

idf.py -B build_esp32s3 reconfigure
idf.py -B build_esp32s3 build
