ot_module(SRCS motors.c
          INCLUDE_DIRS include
          REQUIRES freertos platform storage
          PRIV_REQUIRES activity board events settings tmc2209)
