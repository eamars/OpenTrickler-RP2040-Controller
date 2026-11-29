# The ESP32-S3-Pico's image (ADR-007) into build_esp32s3\, by ESP-IDF (configure_idf.ps1; -ToolsPath as it takes).
# Configured afresh each time, so the image carries this commit's version, as the Pico builds do. ESP-IDF's settings
# are made afresh too: it gives the board's sdkconfig.defaults only to options the build's sdkconfig does not hold yet,
# so a changed default would never reach a build made before it.
param([string]$ToolsPath = "")

. .\configure_idf.ps1 -ToolsPath $ToolsPath

Remove-Item -ErrorAction SilentlyContinue build_esp32s3\sdkconfig
idf.py -B build_esp32s3 reconfigure
idf.py -B build_esp32s3 build
