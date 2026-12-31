#pragma once
extern "C" { int proc_selfpid(); void proc_selfname(char*,int); }
struct proc; extern "C" { struct proc*current_proc(); int proc_suser(struct proc*); }
