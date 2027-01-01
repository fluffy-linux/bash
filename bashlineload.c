/* bashlineload.c -- open the library with line editing and completion. */

/* Copyright (C) 2027 Free Software Foundation, Inc.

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

/* What uses readline is not in bash but in a library, which bash opens when
   it is first needed: bashline.c, bracecomp.c, pcomplete.c, pcomplib.c and
   the builtins bind, complete, compgen and compopt.  Few scripts use any of
   them, and an interactive shell without the library still reads commands,
   without editing.  The library uses the shell's functions and variables,
   which bash exports, as it does for loadable builtins; bash knows the
   library by its `bash_line_editor' alone.

   The history list is the shell's (lib/readline's history library is linked
   into bash), and readline uses it too: the dynamic linker looks for a name
   in the program first. */

#include "config.h"

#if defined (READLINE)

#if defined (HAVE_UNISTD_H)
#  include <unistd.h>
#endif

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>

#include "bashansi.h"
#include "bashintl.h"

#include "shell.h"
#include "bashline.h"
#include "builtins/common.h"
#include "builtins/builtext.h"

#define LINE_EDITOR	"libbash-readline.so"

/* Name the library in an ELF note, so that what packages bash can tell
   without running it; see
   https://uapi-group.org/specifications/specs/elf_dlopen_metadata/. */
#if defined (__ELF__)
#  define DLOPEN_NOTE \
	"[{\"feature\":\"readline\"," \
	"\"description\":\"Line editing and completion\"," \
	"\"priority\":\"recommended\",\"soname\":[\"" LINE_EDITOR "\"]}]"
static const struct {
  uint32_t namesz, descsz, type;
  char name[4];
  char desc[(sizeof DLOPEN_NOTE + 3) / 4 * 4];
} dlopen_note
  __attribute__ ((used, section (".note.dlopen"), aligned (4)))
  = { 4, sizeof DLOPEN_NOTE, 0x407c0c0a, "FDO", DLOPEN_NOTE };
#endif

/* The library's functions and variables; null until it is open. */
const struct line_editor *line_editor = 0;

/* Variables of the shell that the library uses. */

/* Whether or not the library has a list of host names (HOSTFILE). */
int hostname_list_initialized = 0;

/* Non-zero once initialize_readline () has been called. */
int bash_readline_initialized = 0;

/* If non-zero, we do hostname completion, breaking words at `@' and
   trying to complete the stuff after the `@' from our own internal
   host list. */
int perform_hostname_completion = 1;

/* If non-zero, we don't do command completion on an empty line. */
int no_empty_command_completion;

/* Set FORCE_FIGNORE if you want to honor FIGNORE even if it ignores the
   only possible matches.  Set to 0 if you want to match filenames if they
   are the only possible matches, even if FIGNORE says to. */
int force_fignore = 1;

/* Perform spelling correction on directory names during word completion */
int dircomplete_spelling = 0;

/* Expand directory names during word/filename completion. */
#if DIRCOMPLETE_EXPAND_DEFAULT
int dircomplete_expand = 1;
int dircomplete_expand_relpath = 1;
#else
int dircomplete_expand = 0;
int dircomplete_expand_relpath = 0;
#endif

/* When non-zero, perform `normal' shell quoting on completed filenames
   even when the completed name contains a directory name with a shell
   variable reference, so dollar signs in a filename get quoted appropriately.
   Set to zero to remove dollar sign (and braces or parens as needed) from
   the set of characters that will be quoted. */
int complete_fullquote = 1;

#if defined (PROGRAMMABLE_COMPLETION)
/* Non-zero if programmable completion is enabled. */
int prog_completion_enabled = 1;

#if defined (ALIAS)
int progcomp_alias = 0;	/* unavailable to user code for now */
#endif
#endif

static char *bash_completer_word_break_characters = " \t\n\"'@><=;|&(:";
static char *bash_nohostname_word_break_characters = " \t\n\"'><=;|&(:";
/* )) */

/* $COMP_WORDBREAKS: readline's rl_completer_word_break_characters, once
   there is a readline.  Null or dynamically allocated. */
static const char *unopened_word_breaks;
const char **completer_word_breaks = &unopened_word_breaks;

/* Open the library.  Return 0 if that is not possible, and say so the first
   time: the shell then reads lines without editing them. */
int
load_line_editor (void)
{
  static int warned = 0;
  void *library;
  char *why;

  if (line_editor)
    return 1;

  library = dlopen (LINE_EDITOR, RTLD_NOW);
  line_editor = library ? dlsym (library, "bash_line_editor") : 0;
  if (line_editor == 0)
    {
      why = dlerror ();
      if (warned++ == 0)
	internal_warning (_("line editing and completion need the package bash-readline: %s"), why);
      no_line_editing = 1;
      return 0;
    }

  if (*completer_word_breaks == 0)
    reset_completer_word_break_chars ();
  *line_editor->word_breaks = *completer_word_breaks;
  completer_word_breaks = line_editor->word_breaks;

  /* What the shell tells readline when these change (variables.c). */
  if (interactive_shell && posixly_correct)
    {
#if defined (STRICT_POSIX)
      if (no_line_editing == 0)
	*line_editor->prefer_env_winsize = 1;
#endif
      (*line_editor->posix_mode) (1);
    }
  return 1;
}

void
bashline_reinitialize (void)
{
  bash_readline_initialized = 0;
}

void
reset_completer_word_break_chars (void)
{
  *completer_word_breaks = savestring (perform_hostname_completion ? bash_completer_word_break_characters : bash_nohostname_word_break_characters);
}

/* When this function returns, *completer_word_breaks points to dynamically
   allocated memory. */
int
enable_hostname_completion (int on_or_off)
{
  int old_value;
  char *nv, *nval;
  const char *at;

  old_value = perform_hostname_completion;
  perform_hostname_completion = on_or_off != 0;
  if (line_editor)
    *line_editor->special_prefixes = on_or_off ? "$@" : "$";

  /* Now we need to figure out how to appropriately modify and assign
     *completer_word_breaks depending on whether we want hostname completion
     on or off. */

  if (*completer_word_breaks == 0)
    reset_completer_word_break_chars ();
  else
    {
      /* See if we have anything to do. */
      at = strchr (*completer_word_breaks, '@');
      if ((at == 0 && on_or_off == 0) || (at != 0 && on_or_off != 0))
        return old_value;

      /* We have something to do.  Do it. */
      nval = (char *)xmalloc (strlen (*completer_word_breaks) + 1 + on_or_off);

      if (on_or_off == 0)
	{
	  /* Turn it off -- just remove `@' from word break chars.  We want
	     to remove all occurrences of `@' from the char list, so we loop
	     rather than just copy the rest of the list over AT. */
	  for (nv = nval, at = *completer_word_breaks; *at; )
	    if (*at != '@')
	      *nv++ = *at++;
	    else
	      at++;
	  *nv = '\0';
	}
      else
	{
	  nval[0] = '@';
	  strcpy (nval + 1, *completer_word_breaks);
        }

      free ((void *)*completer_word_breaks);
      *completer_word_breaks = nval;
    }

  return (old_value);
}

#if defined (PROGRAMMABLE_COMPLETION)
/* The names that complete one of ACTIONS (pcomplete.h) have changed. */
void
completions_changed (unsigned long actions)
{
  if (line_editor)
    (*line_editor->completions_changed) (actions);
}
#endif

/* The builtins that are in the library.  Hidden: the library has functions of
   the same names, and uses its own. */

static int
line_editor_builtin (sh_builtin_func_t *builtin, WORD_LIST *list)
{
  this_shell_builtin = builtin;		/* pcomplete.c looks at it */
  return ((*builtin) (list));
}

#pragma GCC visibility push(hidden)

int
bind_builtin (WORD_LIST *list)
{
  return (load_line_editor () ? line_editor_builtin (line_editor->bind, list) : EXECUTION_FAILURE);
}

#if defined (PROGRAMMABLE_COMPLETION)
int
complete_builtin (WORD_LIST *list)
{
  return (load_line_editor () ? line_editor_builtin (line_editor->complete, list) : EXECUTION_FAILURE);
}

int
compgen_builtin (WORD_LIST *list)
{
  return (load_line_editor () ? line_editor_builtin (line_editor->compgen, list) : EXECUTION_FAILURE);
}

int
compopt_builtin (WORD_LIST *list)
{
  return (load_line_editor () ? line_editor_builtin (line_editor->compopt, list) : EXECUTION_FAILURE);
}
#endif

#pragma GCC visibility pop

#endif /* READLINE */
