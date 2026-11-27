/*
 * ircII: a new irc client.  I like it.  I hope you will too!
 *
 * Copyright (c) 1990 Michael Sandroff.
 * Copyright (c) 1991, 1992 Troy Rollo.
 * Copyright (c) 1992-1996 Matthew Green.
 * Copyright 1994 Jake Khuon.
 * Copyright 1993, 2016 EPIC Software Labs.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notices, the above paragraph (the one permitting redistribution),
 *    this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The names of the author(s) may not be used to endorse or promote
 *    products derived from this software without specific prior written
 *    permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
#include "irc.h"

/*
 * ɔɩɗɚ -- For an upside down world...
 */

/*
 * XXX The number of global variables is too darn high.
 */

/*
 * irc_version is what $J returns, its the common-name for the version.
 */
const char irc_version[] = "EPIC6-0.0.1";
const char useful_info[] = "epic6 0 0 1";

/*
 * internal_version is what $V returns, its the integer-id for the
 * version, and corresponds to the date of release, YYYYMMDD.
 */ 
const char internal_version[] = "20240826";

/*
 * In theory, this number is incremented for every commit.
 */
const unsigned long	commit_id = 3123;

/*
 * As a way to poke fun at the current rage of naming releases after
 * english words, which often have little or no correlation with outside
 * reality, I have decided to start doing that with EPIC.  These names
 * are intentionally and maliciously silly.  Complaints will be ignored.
 */
const char ridiculous_version_name[] = "Otiose";

#include "status.h"
#include "clock.h"
#include "names.h"
#include "vars.h"
#include "input.h"
#include "alias.h"
#include "output.h"
#include "termx.h"
#include "exec.h"
#include "screen.h"
#include "lastlog.h"
#include "log.h"
#include "server.h"
#include "hook.h"
#include "keys.h"
#include "ircaux.h"
#include "commands.h"
#include "window.h"
#include "exec.h"
#include "timer.h"
#include "newio.h"
#include "parse.h"
#include "levels.h"
#include "extlang.h"
#include "files.h"
#include "ctcp.h"

/*
 * Global variables
 */
	/* 
	 * When a numeric is being processed, this holds the negative value
	 * of the numeric.  Its negative so if we pass it to do_hook, it can
	 * tell its a numeric and not a named ON event.
	 */
	/*
	 * Set by:	numbered_command  (numeric handling)
	 * Used by:	$H -- alias_current_numeric() 
	 *		banner()  (with /set show_numerics for banner)
	 * Thoughts:	Should be per-server, not global.
	 */
	int		current_numeric_ 	= -1;

	/* Set to the time the client booted up */
	/*
	 * Set by:	main() -- as part of the boot process
	 * Used by:	alias_online() -- $F
	 */
	Timespec	start_time;

	/* Set to the current time, each time you press a key. */
	/*
	 * Set by:	main() as part of the boot process
	 *		do_screens() each time you press a key
	 * Used by:	reset_standard_clock -- for /ON IDLE
	 *		alias_idle -- for $E
	 */
	Timespec	idle_time 		= { 0, 0 };

/* Set to 0 when you want to suppress all beeps (such as window repaints) */
	int		global_beep_ok 		= 1;

/* Whether or not the client is dying. */
	int		dead 			= 0;

/* The number of pending SIGINTs (^C) still unprocessed. */
volatile sig_atomic_t	cntl_c_hit 		= 0;

/* This is 1 if you want all logging to be inhibited. Dont leave this on! */
	int		inhibit_logging 	= 0;

/* Output which is displayed without modification by the user */
	int		privileged_output 	= 0;

/* Output which should not trigger %F in hidden windows */
	int		do_window_notifies 	= 1;

	jmp_buf		panic_jumpseat;
	int		system_reset 		= 0;
	intmax_t	sequence_point 		= 0;
	int		inbound_line_mangler 	= 0,
			outbound_line_mangler 	= 0;
	char *		cut_buffer 		= NULL;		/* global cut_buffer */
volatile sig_atomic_t	dead_children_processes;
volatile sig_atomic_t	segv_recurse = 0;

/*
 * If set, outbound connections will be bind()ed to the address
 * specified.  if unset, the default address for your host will
 * be used.  VHosts can be set by the /HOSTNAME command 
 * or via the IRCHOST environment variable.  These variables should
 * be considered read-only.  Dont ever change them.
 *
 * Its important (from a user's point of view) that these never be
 * set to addresses that do not belong to the current hostname.
 * If that happens, outbound connections will fail, and its not my fault.
 */
	char *		LocalIPv4HostName 	= NULL;
	char *		LocalIPv6HostName 	= NULL;


	/*
	 * Flags are weird.
	 * You can use a flag to indicate "this _should_ be done"
	 * You can use a flag to indicate "this _has_ been done".
	 * Sometimes you care if it should be done but hasn't been done yet
	 * Sometimes you don't care at all.
	 * Sometimes flags are named for what they are,
	 * Sometimes flags are named for what they *aren't*.
	 */

	/* The ``DEFAULT'' port used for irc server connections. */
	/*
	 * Set by:	parse_args:  IRCPORT env, or -p command line argument
	 * Used by:	serverinfo_to_newserv() - default port for new servers
	 *
	 * This is weird because if this is 6667, then it also sets the default TLS=no
	 * If you change this to 6697, then it also changes the default TLS=yes
	 * But if you change TLS=yes then we use 6697 no matter what this is.
	 */
	int		irc_port 		= 6667;


	/* Set if the client shall use a full-screen user interface (default: yes) */
	/*
	 *	When 1		The program shall use a full screen character-based user interface
	 *	When 0		The program shall use a line-based interface on stdin/stdout
	 *
	 * Set by:	parse_args --  -d and -b command line arguments
	 *		main() -- if we're not connected to a terminal
	 * Used by:	XXX todo XXX
	 * Thoughts:	Should be renamed. 
	 */
	int		fullscreen_mode 		= 1;

	/* Set if the client is supposed to fork(). (a bot.)  (default: no). */
	/*
	 *	When 0		The program shall use the controlling terminal it was started on
	 *	When -1		The program shall disassociate from the controlling terminal and
	 *			run as a background daemon, but it has not yet done so.
	 *	When 1		The program shall disassociate from the controlling terminal and 
	 *			run as a background daemon
	 *
	 * Set by:	/botmode
	 *		parse_args -- -b command line argument
	 * Used by:	main() -- switching to bot mode, redirecting stdout to /dev/null
	 *		p_kill -- If killed and bot didn't handle, then exit program
	 *			^^^ This is bogus.
	 */
	int		detached 		= 0;

	/* Set to 1 whenever we are in the foreground process group (presumptively: yes) */
	/*
	 *	When 1		The program is currently the fg process of its controlling terminal
	 *			and may therefore use stdin and stdout.
 	 *	When 0		The program is not the fg process of its controlling terminal,
	 *			- Either because it is the bg process
	 *			- or because it is not attached to a controlling terminal
 	 *			and must therefore not use stdin and stdout
	 *
	 * Set by:	term_cont -- if we are the fg or bg process
	 * Used by:	cursor_to_input() -- gated on foreground
	 *		redraw_input -- gated on foreground
	 *		rite() -- controls whether output_with_count() outputs or just counts.
	 *			^^^ This is bogus
	 *		scroll_window -- physical output gated on foreground
	 *		repaint_window_body() -- passed to output_with_count().
	 *		redraw_status() - gated on foreground
	 */
	int		foreground 		= 1;

	/* Set if your IRCRC file is NOT to be loaded on startup. */
	/*
	 * Set by:	parse_args -- -q command line argument
	 * Used by:	parse_args -- cannot use -q and -b; or -q and -s at the same time.
	 *		load_ircrc -- loading your ~/.epicrc is gated on it
	 * Notes: This is heinous
	 */
	int		quick_startup 		= 0;

	/* Set if user does not want to auto-connect to a server upon startup */
	/*
	 * Set by:	parse_args() -- -s command line argument
	 * Used by:	parse_args() -- cannot use -b -and -s at the same time
	 *		main() -- To decide whether to connect or show server list at startup.
	 */
	int		dont_connect 		= 0;

static	char	*epicrc_file 	  = NULL;	/* full path .epicrc file */
	char	*startup_file 	  = NULL,	/* Set when epicrc loaded */
		*my_homedir 	  = NULL,	/* path to users home dir */
		*irc_lib 	  = NULL,	/* path to the ircII library */
		*default_channel  = NULL,	/* Channel to join on connect */
		default_nickname[NICKNAME_LEN + 1],	/* users nickname */
		*send_umode 	  = NULL;	/* sent umode */
static	char 	*default_hostname = NULL;	/* Vhost the user wants to use */

/* Constants */
const char	empty_string[] = "",		/* just an empty string */
		space[] = " ",			/* just a lonely space */
		on[] = "ON",
		zero[] = "0",
		one[] = "1",
		star[] = "*",
		dot[] = ".",
		comma[] = ",";

static	char	switch_help[] =
"Usage: epic6 [switches] [nickname] [server list]                     \n\
  The [nickname] can be up to 30 characters long                      \n\
  The [server list] are one or more server descriptions               \n\
  The [switches] are zero or more of the following:                   \n\
      -a\tThe [server list] adds to default server list               \n\
      -b\tThe program should run detached ``bot mode''                \n\
      -B\tLoads your .ircrc file before you connect to a server.      \n\
      -d\tThe program should run in ``dumb mode'' (no fancy screen)   \n\
      -h\tPrint this help message                                     \n\
      -q\tThe program will not load your .ircrc file                  \n\
      -s\tThe program will not connect to a server upon startup       \n\
      -v\tPrint the version of this irc client and exit               \n\
      -x\tRun the client in full X_DEBUG mode                         \n\
      -c <chan>\tJoin <chan> after first connection to a server       \n\
      -H <host>\tUse a virtual host instead of default hostname	      \n\
      -l <file>\tLoads <file> instead of your .ircrc file             \n\
      -L <file>\tLoads <file> instead of your .ircrc file             \n\
      -n <nick>\tThe program will use <nick> as your default nickname \n\
      -p <port>\tThe program will use <port> as the default portnum   \n\
      -z <user>\tThe program will use <user> as your default username \n";


/* * */
#if 0
typedef void 	(*AtExitFunction) (void);
#endif
	AtExitFunction	at_exit_functions[128];
	int		next_at_exit_function_refnum = 0;

void	at_irc_exit (AtExitFunction f)
{
	if (next_at_exit_function_refnum >= 127)
		return;

	at_exit_functions[next_at_exit_function_refnum++] = f;
}

/* 
 * XXX Is this the end of the global variables? gah.
 */

static SIGNAL_HANDLER(sig_irc_exit)
{
	irc_exit(1, NULL);
}

/* irc_exit: cleans up and leaves */
/*
 * The exit() code of epic is always 0.
 * If you need to trap a signal, run under gdb.
 */
void	irc_exit (int really_quit, const char *format, ...)
{
	char *	buffer = NULL;
	char *	quit_message = NULL;
	int	old_window_display;
	VARIABLE	value;

	/*
	 * If we get called recursively, something is hosed.
	 * Each recursion we get more insistant.
	 */
	if (dead == 1)
		exit(1);			/* Take that! */
	if (dead == 2)
		_exit(1);			/* Try harder */
	if (dead >= 3)
		kill(getpid(), SIGKILL);	/* DIE DIE DIE! */

	/* Faults in the following code are just silently punted */
	dead++;	

	if (really_quit == 0)	/* Don't clean up if we're crashing */
		goto die_now;

	if (format)
	{
		va_list arglist;
		va_start(arglist, format);
		malloc_vsprintf(&buffer, format, arglist);
		va_end(arglist);
		quit_message = buffer;
	}
	else
	{
		buffer = malloc_strdup("Default");
		quit_message = NULL;
	}

	/* Do some clean up */
	do_hook(EXIT_LIST, "%s", buffer);
	servers_close_all(quit_message);	/* XXX Why not use buffer? */
	new_free(&buffer);
	quit_message = NULL;

	value.integer = 0;
	logger(&value);
	get_child_exit(-1);  /* In case some children died in the exit hook. */
	clean_up_processes();
	close_all_dbms();

	/* Arrange to have the cursor on the input line after exit */
	if (fullscreen_mode)
	{
		cursor_to_input();
		term_cr();
		term_flush();
		term_clear_to_eol();
		term_flush();
		term_reset();
	}
	
	/* Try to free as much memory as possible */
	old_window_display = swap_window_display(0);
/*	dumpcmd(NULL, NULL, NULL); */
	remove_channel(NULL, 0);
	set_lastlog_size(&value);
	delete_all_windows();
	server_list_remove_all();

	remove_bindings();
	flush_on_hooks();
	flush_all_symbols();
	swap_window_display(old_window_display);

	for (int i = 0; i < next_at_exit_function_refnum; i++)
		at_exit_functions[i]();
		
	printf("\r");
	fflush(stdout);

	if (really_quit)
		exit(0);

die_now:
	my_signal(SIGABRT, SIG_DFL);
	kill(getpid(), SIGABRT);
	kill(getpid(), SIGQUIT);
	exit(1);
}


/* 
 * This is needed so that the fork()s we do to read compressed files dont
 * sit out there as zombies and chew up our fd's while we read more.
 */
static SIGNAL_HANDLER(child_reap)
{
	dead_children_processes = 1;
}


/* sigsegv: something to handle segfaults in a nice way */
static SIGNAL_HANDLER(coredump)
{
	if (segv_recurse++)
		exit(1);

	if (!dead)
	{
		term_reset();
		fprintf(stderr, "\
									\n\
									\n\
									\n\
* * * * * * * * * * * * * * * * * * * * * * * *				\n\
EPIC has trapped a critical protection error.				\n\
This is probably due to a bug in the program.				\n\
									\n\
If you have access to the 'BUG_FORM' in the ircII source distribution,	\n\
we would appreciate your filling it out if you feel doing so would	\n\
be helpful in finding the cause of your problem.			\n\
									\n\
If you do not know what the 'BUG_FORM' is or you do not have access	\n\
to it, please dont worry about filling it out.  You might try talking	\n\
to the person who is in charge of IRC at your site and see if you can	\n\
get them to help you.							\n\
									\n\
This version of EPIC is --->[%s (%lu)]					\n\
The date of release is  --->[%s]					\n\
									\n\
* * * * * * * * * * * * * * * * * * * * * * * *				\n\
The program will now terminate.						\n", irc_version, commit_id, internal_version);

		fflush(stdout);
		panic_dump_call_stack();

		while ((x_debug & DEBUG_CRASH) && !sleep(1)) {};
	}

	/*
	 * If you have /xdebug crash, then we irc_exit() will fall
	 * through and throw signals (to trap you to gdb) rather
	 * than calling exit() which would lose the stack trace.
	 */
        if (x_debug & DEBUG_CRASH)
                irc_exit(0, "Hmmm. %s (%lu) has another bug.  Go figure...",
			irc_version, commit_id);
        else
                irc_exit(1, "Hmmm. %s (%lu) has another bug.  Go figure...",
			irc_version, commit_id);
}

/*
 * cntl_c: emergency exit.... if somehow everything else freezes up, hitting
 * ^C five times should kill the program.   Note that this only works when
 * the program *is* frozen -- if it doesnt die when you do this, then the
 * program is functioning correctly (ie, something else is wrong)
 */
static SIGNAL_HANDLER(cntl_c)
{
	/* after 5 hits, we stop whatever were doing */
	if (cntl_c_hit++ >= 4)
		irc_exit(1, "User pressed ^C five times.");
	else if (cntl_c_hit > 1)
		kill(getpid(), SIGUSR2);
}

static SIGNAL_HANDLER(nothing)
{
	/* nothing to do! */
}

static SIGNAL_HANDLER(sig_user1)
{
	say("Got SIGUSR1, closing EXECed processes");
	clean_up_processes();
}

static SIGNAL_HANDLER(sig_user2)
{
	system_exception++;
}

static	void	show_version (void)
{
	printf("ircII %s (Commit id: %lu) (Date of release: %s) (git: %s)\n\r", 
			irc_version, commit_id, internal_version, git_commit);
	printf("Compile metadata: %s\n", compile_info);
	printf("Compiler: %s\n", compiler_version);
	printf("Configure options: %s\n", configure_args);
	printf("Compilation FLAGS: %s\n", compile_cflags);
	printf("Compilation LIBS: %s\n", compile_libs);
	printf("Compilation link: %s\n", final_link);
	printf("OpenSSL version: %#8.8lx\n", OpenSSL_version_num());
	printf("OpenSSL version: %s\n", OpenSSL_version(OPENSSL_VERSION));
	exit(0);
}

/*
 * parse_args: parse command line arguments for irc, and sets all initial
 * flags, etc. 
 *
 * major rewrite 12/22/94 -jfn
 * major rewrite 02/18/97 -jfn
 *
 * Sanity check:
 *   Supported flags: -a, -b, -B, -d, -f, -F, -h, -q, -s -v, -x
 *   Flags that take args: -c, -l, -L, -n, -p, -z
 *
 * We use getopt() so that your local argument passing convension
 * will prevail.  The first argument that occurs after all of the normal 
 * arguments have been parsed will be taken as a default nickname.
 * All the rest of the args will be taken as servers to be added to your
 * default server list.
 *
 * What gets set (or reset) here
 *	/SET DEFAULT_USERNAME
 *	/SET DEFAULT_REALNAME
 * 	my_homedir
 *	irc_port
 *	epicrc_file
 *	irc_lib
 *	send_umode
 *	/SET LOAD_PATH
 *	fullscreen_mode
 *	quick_startup
 *	dont_connect
 *	detached
 *	x_debug
 *	default_channel
 *	nickname
 *	and the server list is initialized
 */
static	void	parse_args (int argc, char **argv)
{
	int 		ch;
	int 		append_servers = 0;
	struct passwd *	entry = NULL;
	char *		ptr = (char *) 0;
	const char *	cptr = NULL;
	char *		the_path = NULL;


	/* * * */
	/*
	 * PHASE 1 - Initialize default values from environment vars
	 */

	/*
	 * Default Username
	 * XXX - This belongs somewhere else.
	 */
	if ((cptr = getenv("IRCUSER")))
		fprintf(stderr, "Username %s from IRCUSER\n", cptr);
	if (empty(cptr))
	{
		entry = my_getpwuid(getuid());

		if (entry && entry->pw_name && *(entry->pw_name))
		{
			cptr = entry->pw_name;
			fprintf(stderr, "Username %s from pw entry\n", cptr);
		}
	}
	if (empty(cptr))
	{
		cptr = "default";		/* wut? */
		fprintf(stderr, "Username %s\n", cptr);
	}
	set_var_value(DEFAULT_USERNAME_VAR, cptr, 0);

	/*
	 * Default Nickname
	 */
	*default_nickname = 0;
	cptr = getenv("IRCNICK");
	if (empty(cptr))
		cptr = getenv("NICK");
	if (empty(cptr))
		cptr = get_string_var(DEFAULT_USERNAME_VAR);
	if (!cptr || !*cptr)
		cptr = "EPICUser";		/* The most bogus of all fallbacks! */
	strlcpy(default_nickname, cptr, sizeof default_nickname);

	/*
	 * Default Realname 
	 */
	cptr = getenv("IRCNAME");
	if (empty(cptr))
		cptr = getenv("NAME");
	if (empty(cptr))
		cptr = getenv("REALNAME");
	if (empty(cptr))
		cptr = get_string_var(DEFAULT_REALNAME_VAR);
	if (empty(cptr))
	{
		if ((entry = my_getpwuid(getuid())))
		{
			if (entry->pw_gecos && *(entry->pw_gecos))
			{
				if ((ptr = strchr(entry->pw_gecos, ',')))
					*ptr = 0;
				cptr = entry->pw_gecos;
			}
		}
	}
	if (empty(cptr))
		cptr = get_string_var(DEFAULT_USERNAME_VAR);	/* This is always set above */

	set_var_value(DEFAULT_REALNAME_VAR, cptr, 0);

	/*
	 * Default homedir:
	 * First, $HOME
	 * Then, whatever your /etc/passwd says (if you have one)
	 * And finally / if all else fails.
	 */
	cptr = NULL;
	if (empty(cptr))
		cptr = getenv("HOME");
	if (empty(cptr))
	{
		if (entry || (entry = my_getpwuid(getuid())))
			cptr = entry->pw_dir;
	}
	if (empty(cptr))
		cptr = "/";
	malloc_strcpy(&my_homedir, cptr);


	/*
	 * Default port
	 */
	if ((cptr = getenv("IRCPORT")))
		irc_port = my_atol(cptr);

	/*
	 * Default startup file
	 */
	if ((cptr = getenv("EPICRC")))
		malloc_strcpy(&epicrc_file, cptr);
	else if ((cptr = getenv("IRCRC")))
		malloc_strcpy(&epicrc_file, cptr);
	else
	{
		char *x;
		x =  malloc_strdup2(my_homedir, EPICRC_NAME);
		if (!file_exists(x))
		{
			new_free(&x);
			x =  malloc_strdup2(my_homedir, IRCRC_NAME);
		}
		malloc_strcpy(&epicrc_file, x);
		new_free(&x);
	}

	/*
	 * Default IRCLIB (to use for /set load_path) 
	 */
	if ((cptr = getenv("IRCLIB")))
		irc_lib = malloc_strdup2(cptr, "/");
	else
		irc_lib = malloc_strdup(IRCLIB);

	/*
	 * Default User Mode (ie, +i)
	 */
	if ((cptr = getenv("IRCUMODE")))
		send_umode = malloc_strdup(cptr);

	/*
	 * Default /SET LOAD_PATH
	 */
	if ((cptr = getenv("IRCPATH")))
		the_path = malloc_strdup(cptr);
	else
		the_path = malloc_sprintf(NULL, DEFAULT_IRCPATH, irc_lib);

	set_var_value(LOAD_PATH_VAR, the_path, 0);
	new_free(&the_path);

	/*
	 * Default VHOST
	 */
	if ((cptr = getenv("IRCHOST")) && *cptr)
		malloc_strcpy(&default_hostname, cptr);

	/*
	 * Default Channel to join on first connect
	 */
	if ((cptr = getenv("IRCCHANNEL")) && *cptr)
		default_channel = malloc_strdup(cptr);

	/* * * */
	/* 
	 * PHASE 2 - Parse command line arguments 
	 *
	 * Command line arguments override environment variables
	 */
	while ((ch = getopt(argc, argv, "aBbc:dhH:l:L:n:p:qsSvxz:")) != EOF)
	{
		/* 
		 * 'optarg' and 'optind' are declared in <unistd.h> by at 
		 * least Issue 2, and do not need to be declared by us.
		 */

		switch (ch)
		{
			case 'v':	/* Output ircII version */
				show_version();
				/* NOTREACHED */
				exit(0);

			case 'p': 	/* Overrule IRCPORT */
				irc_port = my_atol(optarg);
				break;

			case 'd': 	/* disable fullscreen mode */
				fullscreen_mode = 0;
				break;

			case 'l': 	/* Overrule IRCRC/EPICRC */
			case 'L': 	
				malloc_strcpy(&epicrc_file, optarg);
				break;

			case 'a': 	/* append server, not replace */
				append_servers = 1;
				break;

			case 'q': 	/* quick startup -- no .ircrc */
				quick_startup = 1;
				break;

			case 's': 	/* dont connect - let user choose server */
				dont_connect = 1;
				break;
			
			case 'S':
				/* Historical option */
				break;

			case 'b':	/* "bot mode" - implies -d as well */
				fullscreen_mode = 0;
				detached = -1;
				break;

			case 'n':	/* Overrules IRCNICK */
				strlcpy(default_nickname, optarg, sizeof default_nickname);
				break;

			case 'x': 	/* x_debug flag - danger! */
				x_debug = (unsigned long)0x0fffffff;
				break;

			case 'z':	/* Overrule IRCUSER */
				set_var_value(DEFAULT_USERNAME_VAR, optarg, 0);
				break;

			case 'B':
				/* Historical option */
				break;

			case 'c':	/* Overrule IRCCHANNEL */
				malloc_strcpy(&default_channel, optarg);
				break;

			case 'H':	/* Overrule IRCHOST */
				malloc_strcpy(&default_hostname, optarg);
				break;

			default:
			case 'h':
			case '?':
				fputs(switch_help, stderr);
				exit(1);
		} /* End of switch */
	}
	argc -= optind;
	argv += optind;

	/*
	 * If the first naked argument after flags looks like a nickname,
	 * then it is the default nickname, overruling IRCNICK and -n
	 */
	if (argc && **argv && !strchr(*argv, '.'))
		strlcpy(default_nickname, *argv++, sizeof default_nickname), argc--;

	/*
 	 * "default_nickname" needs to be valid before we call build_server_list,
	 * so do a final check on whatever default_nickname we're going to use.
	 */
	if (!*default_nickname)
		strlcpy(default_nickname, get_string_var(DEFAULT_USERNAME_VAR), 
				sizeof default_nickname);

	/*
	 * All further naked arguments are taken as server descriptions.
	 */
	for (; *argv; argc--, argv++)
		if (**argv)
			serverdesc_insert(*argv);

	/*
	 * Find and build the server lists...
	 */
	if ((cptr = getenv("IRCSERVER")))
	{
		char *	arg;
		char *	ptr_;

		ptr_ = ptr = malloc_strdup(cptr);
		while ((arg = next_arg(ptr, &ptr)))
			serverdesc_insert(arg);
		new_free(&ptr_);
	}

	if (!server_list_size() || append_servers)
		serverdesc_import_default_file();

	return;
}

static	void	init_vhosts_stage2 (void)
{
	/*
	 * Figure out our virtual hostname, if any.
	 */
	if (default_hostname)
	{
		char *s = set_default_hostnames(default_hostname);
		fprintf(stderr, "%s\n", s);
		new_free(&s);
	}
	new_free(&default_hostname);
}

/* fire scripted signal events -pegasus */
static void	do_signals(void)
{
	int sig_no;

	signals_caught[0] = 0;
	for (sig_no = 1; sig_no < MY_SIG_MAX; sig_no++)
	{
		while (signals_caught[sig_no])
		{
			do_hook(SIGNAL_LIST, "%d %ld", sig_no,
				(long)signals_caught[sig_no]);
			do_hook(SIGNAL_LIST, "%s %ld", get_signal_name(sig_no),
				(long)signals_caught[sig_no]);
			signals_caught[sig_no]--;
		}
	}
}

/*
 * io - Handle one event (the event looper)
 *
 * Arguments:
 *	what	- Who the caller is.  Gives the user context in case of a runaway
 *
 * The main event looper calls this function in an infinite loop.
 *	It handles one "cycle" or "sequence point".
 *	1. Handle a "system reset"
 *	2. Handle user pressing ^C 5 times if we're "stuck"
 *	3. Keep track of the recursion level
 * 	4. Figure out when the next /TIMER expires (this may be 0)
 *	5. SLEEP until something needs to happen
 *	   a. If the /TIMER expired, run it
 *	   b. If we got a signal, keep track of that
 *	   c. If an fd is ready, data from it was buffered up
 *	        What we're expected to do is consume that data.
 *	6. Do routine post-processing tasks:
 *	   a. Process signals
 *	   b. Reap dead children processes
 *	   c. Run /DEFERed commands
 *	   d. Verify referential integrity of windows and servers
 *	   e. Verify referential integrity of windows and channels
 *	   f. If necessary, redraw the entire screen
 *	   g. If necessary, redraw specific windows
 *	   h. Move the cursor back to the input line
 *	7. Unwind the recursion level and sanity check it.
 *
 * In theory, every time through the loop is "clean" -- one thing happens,
 * and there is no carry-over state to the next loop.  However, that is not
 * perfect, and the loop is self-correcting, and has some failsafes:
 *	1. Polling loop
 *	2. User presses ^C 5 times when the client is jammed
 *	3. Excessive recursion (in a script or otherwise)
 *
 * Notes:
 *	This is re-entrant, and you can call it, but you should only call it
 *	when you are waiting for something specific to happen before you continue.
 *	Callbacks are better than recursion.
 */
void	io (const char *what)
{
static	const	char	*caller[51] = { NULL }; /* XXXX */
static	int		level = 0,
			old_level = 0,
			last_warn = 0;
	Timespec	timer;

	sequence_point++;

	/* If someone requested a complete screen redraw, do it first */
	if (need_redraw)
		redraw_all_screens();

	/* Phase 1 - Housekeeping */
	/*
	 * When panic() is called, the program is returned to main().
	 * Both this function and other functions need to be informed
	 * so if they have a stack data structure they can clean that up.
	 */
	if (system_reset)
	{
		int	i;

		system_reset = 0;
		for (i = 0; i < 51; i++)
			caller[i] = NULL;

		/* 
		 * The context queue tracks which window output 
		 * should go to.  If there has been a panic(),
		 * then that needs to be cleaned up as well.
		 */
		check_context_queue(1);
		level = 0;
		old_level = 0;
		last_warn = 0;
	}

	cntl_c_hit = 0;
	level++;

	if (x_debug & DEBUG_WAITS)
	{
	    if (level != old_level)
	    {
		debug(DEBUG_WAITS, "Moving from io level [%d] to level [%d] from [%s]", 
				old_level, level, what);
		old_level = level;
	    }
	}

	/* Try to avoid letting recursion of io() to get out of control */
	if (level && (level - last_warn == 5))
	{
	    last_warn = level;
	    yell("io's recursion level is [%d],  [%s]<-[%s]<-[%s]<-[%s]<-[%s]",
			level, what, caller[level-1], caller[level-2], 
					caller[level-3], caller[level-4]);
	    if (level % 50 == 0)
		panic(1, "Ahoy there matey!  Abandon ship!");
	}
	else if (level && (last_warn - level == 5))
	    last_warn -= 5;

	caller[level] = what;


	/* Phase 2 - Let's do this! */
	/* Calculate the time to the next synthetic event */
	timer = TimerTimeout();

	/* GO AHEAD AND WAIT FOR SOME DATA TO COME IN */
	make_window_current_by_refnum(0);
	cursor_to_input();
	switch (do_wait(&timer))
	{
		/* Timeout -- Need to do timers */
		case 0:
		{
			ExecuteTimers();
			break;
		}

		/* Interrupted system call -- check for SIGINT */
		case -1:
		{
			if (cntl_c_hit)		/* SIGINT is useful */
			{
				/* Again, the client is not jammed */
				user_input_byte('\003');
				cntl_c_hit = 0;
			}
			else if (errno != EINTR) /* Deal with EINTR */
				yell("Select failed with [%s]", strerror(errno));
			break;
		}

		/* Check it out -- something is on one of our descriptors. */
		default:
		{
			do_filedesc();
			break;
		} 
	}

	/*
	 * The user may hit ^C at any time; but there is always
	 * a race condition between the user input and the main loop.
	 * So at the top of every loop we see if the user hit ^C when
	 * we were busy doing something else.  If so, we treat that
	 * as an ordinary keypress.
	 *
	 * If the user manages to hit ^C twice while we were busy 
	 * doing something else, then the client was jammed, and we 
	 * would not want to treat those ^C's as user input.
	 *
	 * XXX I'm not 100% sure about the placement of this.
	 */
	if (cntl_c_hit > 0 && system_exception == 0)
	{
		/* The client is not jammed */
		user_input_byte('\003');
		cntl_c_hit = 0;
	}


	/*
	 * Phase 3 - some things need to happen automatically, 
	 * but are not event-triggered.  Each time through the
	 * loop we do general client housekeeping synchronously.
	 */

	/* Throw /on signal for the user */
	if (signals_caught[0] != 0)
		do_signals();

	/* Account for dead child processes */
	get_child_exit(-1);

	/* Run /DEFERed commands */
	if (level == 1 && need_defered_commands)
		do_defered_commands();

	/* Make sure all the servers are connected that ought to be */
	window_check_servers();

	/* Make sure all the channels are joined that ought to be */
	window_check_channels();

	/* If someone requested a complete screen redraw, do it now */
	if (need_redraw)
		redraw_all_screens();

	/* 
	 * There is a status expando for the sequence point counter.
	 * To avoid spurious status redraws, you have to tell epic
	 * that you want each sequence point to update the status bar.
	 */
	if (x_debug & DEBUG_SEQUENCE_POINTS)
		update_all_status();

	/* Make sure all the windows and status bars are made current */
	update_all_windows();

	/* Move the cursor back to the input line */
	cursor_to_input();

	/* Release this io() accounting level */
	caller[level] = NULL;
	level--;

	if (level == 0)
		check_context_queue(0);

	return;
}

/*************************************************************************/
static void    load_ircrc (void)
{
	if (startup_file || quick_startup)
		return;

	if (epicrc_file && access(epicrc_file, R_OK) == 0)
		startup_file = malloc_strdup(epicrc_file);
	else
		startup_file = malloc_strdup("global");

	load("LOAD", startup_file, empty_string);
}

/*************************************************************************/
int 	main (int argc, char *argv[])
{
	/* Unless/until the user chooses something else, we use the "C" locale */
	setlocale(LC_ALL, "");
	setlocale(LC_NUMERIC, "C");

	/* Some things are always done in UTF-8 */
	create_utf8_locale();

	/*
	 * The 'panic' thing depends on how far along in initialization we are.
	 * If we panic early, then we just want to exit.  At this point, we
	 * haven't done anything reversible; but later on we will reset the 
	 * jumpseat to reflect cleanups we need to do before shutting down.
	 *
	 * This gets moved to the end of main() once we're up.
	 */
	if (setjmp(panic_jumpseat))
		exit(1);

	/* The preliminaries are now done.  Let's boot! */
	/*
	 * These functions initialize/establish global variables
	 * that used to be hardcoded at compile time.  The order
	 * is important because some of them use global variables
	 * initialized by previous functions.
	 */
        get_time(&start_time);
	init_levels();
	init_transforms();
	init_recodings();
	init_variables_stage1();
	init_vhosts_stage1();
	parse_args(argc, argv);
	init_binds();
	init_keys();
	init_commands();
	init_functions();
	init_expandos();
	init_newio();
	init_ctcp();
	init_ares();
	init_vhosts_stage2();

	/*
	 * If we've gotten this point, we've booted successfully.
	 */
	fprintf(stderr, "EPIC VI -- %s\n", ridiculous_version_name);
	fprintf(stderr, "EPIC Software Labs (2025)\n");
	fprintf(stderr, "Version (%s), Commit Id (%lu) -- Date (%s)\n", 
				irc_version, commit_id, internal_version);
	fprintf(stderr, "%s\n", compile_info);
	fprintf(stderr, "OpenSSL version: %#8.8lx\n", OpenSSL_version_num());

	/* If we're a bot, do the bot thing. */
	if (detached == -1)
	{
		pid_t	child_pid;

		child_pid = fork();

		/* Error */
		if (child_pid == -1)
		{
			fprintf(stderr, "Could not fork a child process: %s\n",
					strerror(errno));
			_exit(1);
		}

		/* Parent */
		else if (child_pid > 0)
		{
			fprintf(stderr, "Process [%d] running detached\n",
					child_pid);
			_exit(0);
		}

		/* Child */
		else
		{
			if (setsid() < 0)
			{
				fprintf(stderr, "setsid() failed: %s \n",
						strerror(errno));
				_exit(0);
			}
			if (!freopen("/dev/null", "r", stdin)) 
				(void) 0;
			if (!freopen("/dev/null", "w", stdout)) 
				(void) 0;
			if (!freopen("/dev/null", "w", stderr))
				(void) 0;
			detached = 1;
			fullscreen_mode = 0;
		}
	}
	else
	{
		fprintf(stderr, "Process [%d]", getpid());
		if (isatty(0))
		{
			Filename	tname;

			memset(&tname, 0, sizeof(tname));
			if (ttyname_r(0, tname, sizeof(tname)))
				fprintf(stderr, " I thought you were connected to a tty, but I guess I was wrong.");
			else
				fprintf(stderr, " connected to tty [%s]", tname);
		}
		else
			fullscreen_mode = 0;
		fprintf(stderr, "\n");
	}

	init_signals();
	init_signal_names();

	/* these should be taken by both terminfo and non-terminfo displays */
	my_signal(SIGSEGV, coredump);
	my_signal(SIGBUS, coredump);
	my_signal(SIGQUIT, SIG_IGN);
	my_signal(SIGHUP, sig_irc_exit);
	my_signal(SIGTERM, sig_irc_exit);
	my_signal(SIGPIPE, SIG_IGN);
	my_signal(SIGCHLD, child_reap);
	my_signal(SIGINT, cntl_c);
	my_signal(SIGALRM, nothing);
	my_signal(SIGUSR1, sig_user1);
	my_signal(SIGUSR2, sig_user2);
	my_signal(SIGCONT, term_cont);
	my_signal(SIGWINCH, sig_refresh_screen);
	if (detached)
	{
		my_signal(SIGHUP, SIG_IGN);
		fullscreen_mode = 0;		/* Just in case */
	}

	/*
	 * This is the point where we start messing with the
	 * terminal, so any panics here need to reset the 
	 * terminal.  We still must shut down though.
	 */
	if (setjmp(panic_jumpseat))
	{
		if (fullscreen_mode)
		{
			/* 
			 * I copied this from irc_exit() but i should 
			 * make this a function.
			 */
			cursor_to_input();
			term_cr();
			term_flush();
			term_clear_to_eol();
			term_flush();
			term_reset();
		}
		exit(1);
	}
	
	init_display();
        create_new_screen(1);
        new_window(main_screen);
        update_all_windows();
	redraw_input(-1, UPDATE_ALL);

	/*
	 * AT THIS POINT YOU CAN/MUST USE SAY()/YELL()/etc
	 * and you must not use fprintf(stderr) etc
	 */
	set_context(-1, -1, NULL, NULL, LEVEL_OTHER);

	/*
	 * This initializes all /SETs, but the most important
	 * ones are the status bar ones.  Status bar redraws
	 * are turned off right now, so the first time we
	 * call build_status() it will call init_status() and
	 * initialize data structures.  Then we allow status
	 * bar redraws, and call build_status() to actually
	 * draw the status bars!
	 */
	init_variables_stage2();
	build_status(NULL);
	permit_status_update(1);
	build_status(NULL);

	/*
	 * Initialize a bunch of /BINDs based on your TERM
	 */
	init_termkeys();

	/* The all-collecting stack frame */
	make_local_stack("TOP");

	load_ircrc();

	if (dont_connect)
		say("You have chosen not to connect to a server.  Use /SERVER to see your server list");
	else
		set_window_server(0, 0);	/* Connect to default server */

	/* The user may have used /server in their startup script */
	window_check_servers();

	get_time(&idle_time);
	update_system_timer(NULL);

	/*
	 * We are now at full operation.
	 *
	 * The first time setjmp() returns 0 (thus is false and falls through)
	 * The second time it returns != 0 (thus is true, and calls itself twice)
	 * Consequently, this loop assures that panic_jumpseat is initialized.
	 * You can return here later with longjmp(panic_jumpseat);
	 */
	while (setjmp(panic_jumpseat))
		system_reset = 1;

	for (;;system_exception = 0)
		io("main");
	/* NOTREACHED */
}
