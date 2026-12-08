#ifndef COMMAND_H
#define COMMAND_H

#include "registry.h"
#include "resp.h"

int execute(DBRegistry *reg, char *line);
int execute_resp(DBRegistry *reg, int argc, char **argv, RespBuf *out, int *should_close);

#endif
