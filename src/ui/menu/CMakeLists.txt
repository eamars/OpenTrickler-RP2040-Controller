ot_module(SRCS menu_console.c menu.c menu_nav.c
          INCLUDE_DIRS include
          REQUIRES activity
          PRIV_REQUIRES api calibration charge charge_profiles cleanup events freertos gate gate_walk http_server job_steps jobs mini_12864
                        motors platform
                        profile remote_control scale settings storage system update update_fetch version
                        wireless)
