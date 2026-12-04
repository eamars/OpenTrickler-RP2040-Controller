ot_module(SRCS servo_gate.c
          INCLUDE_DIRS include
          REQUIRES gate
          PRIV_REQUIRES activity board freertos platform settings storage)
