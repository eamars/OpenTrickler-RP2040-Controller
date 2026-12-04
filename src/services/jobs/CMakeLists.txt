ot_module(SRCS jobs.c
          INCLUDE_DIRS include
          REQUIRES activity job_steps
          PRIV_REQUIRES freertos platform)
