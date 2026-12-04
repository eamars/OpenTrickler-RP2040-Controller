ot_module(SRCS gate_walk.c gate_walk_steps.c
          INCLUDE_DIRS include
          REQUIRES activity job_steps
          PRIV_REQUIRES events gate jobs settings storage)
