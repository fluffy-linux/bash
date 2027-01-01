/* bashline.h -- interface to the bash readline functions in bashline.c. */

/* Copyright (C) 1993-2024 Free Software Foundation, Inc.

   This file is part of GNU Bash, the Bourne Again SHell.

   Bash is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   Bash is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with Bash.  If not, see <http://www.gnu.org/licenses/>.
*/

#if !defined (_BASHLINE_H_)
#define _BASHLINE_H_

#include "stdc.h"

/* What the library with line editing and completion gives the shell, and the
   shell uses of readline (bashlineload.c). */
struct line_editor {
  /* readline's variables */
  const unsigned long *state;
  const int *done, *dispatching, *editing_mode;
  int *prefer_env_winsize;
  const char **word_breaks, **special_prefixes;

  /* readline's functions */
  int (*variable_bind) (const char *, const char *);
  int (*reset_terminal) (const char *);
  void (*set_screen_size) (int, int);
  void (*reset_screen_size) (void);
  void (*cleanup_after_signal) (void);
  int (*set_timeout) (unsigned int, unsigned int);

  /* Reading the shell's commands */
  char *(*read_command) (const char *);
  int (*re_edit) (const char *);
  void (*posix_mode) (int);
  void (*reset) (void);
  void (*set_event_hook) (void);
  void (*restore_terminal) (void);
  void (*set_directory_hook) (void);
  void (*clear_hostname_list) (void);

  /* read -e */
  void *(*begin_read) (FILE *, int, int);
  char *(*read_line) (char *, char *, int, int);
  void (*end_read) (void *);

  /* Programmable completion, and the builtins */
  void (*completions_changed) (unsigned long);
  sh_builtin_func_t *bind, *complete, *compgen, *compopt;
};

extern const struct line_editor *line_editor;

extern int load_line_editor (void);

/* RL_ISSTATE, where there may be no readline */
#define LINE_EDITOR_ISSTATE(x)	(line_editor && (*line_editor->state & (x)))

extern int bash_readline_initialized;
extern int hostname_list_initialized;

/* these are controlled via shopt */
extern int perform_hostname_completion;
extern int no_empty_command_completion;
extern int force_fignore;
extern int dircomplete_spelling;
extern int dircomplete_expand;
extern int dircomplete_expand_relpath;
extern int complete_fullquote;

extern const char **completer_word_breaks;

extern void posix_readline_initialize (int);
extern void reset_completer_word_break_chars (void);
extern int enable_hostname_completion (int);
extern void initialize_readline (void);
extern void bashline_reset (void);
extern void bashline_reinitialize (void);
extern int bash_re_edit (const char *);

extern void bashline_set_event_hook (void);
extern void bashline_reset_event_hook (void);

extern void uw_rl_set_signals (void *);

extern int bind_keyseq_to_unix_command (char *);
extern int bash_execute_unix_command (int, int);
extern int print_unix_command_map (void);
extern int unbind_unix_command (char *);

extern char **bash_default_completion (const char *, int, int, int, int);

extern void bashline_set_filename_hooks (void);
extern void set_directory_hook (void);

/* Used by programmable completion code. */
extern char *command_word_completion_function (const char *, int);
extern char *bash_groupname_completion_function (const char *, int);
extern char *bash_servicename_completion_function (const char *, int);

extern char **get_hostname_list (void);
extern void clear_hostname_list (void);

extern char **bash_directory_completion_matches (const char *);
extern char *bash_dequote_text (const char *);

extern char *bashline_read_command (const char *);
extern void bashline_restore_terminal (void);

extern void *bashline_begin_read (FILE *, int, int);
extern char *bashline_read_line (char *, char *, int, int);
extern void bashline_end_read (void *);

#endif /* _BASHLINE_H_ */
