/*
 * functions.c -- Built-in functions for ircII
 *
 * Copyright (c) 1990 Michael Sandroff.
 * Copyright (c) 1991, 1992 Troy Rollo.
 * Copyright (c) 1992-1996 Matthew Green.
 * Copyright 1993, 2026 EPIC Software Labs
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
/*
 * Some of the "others" include:
 *	Matt Carothers 			Colten Edwards
 *	James Sneeringer		Eli Sand
 */
/*
 * I split alias.c because it was just getting out of hand.
 */

#include "irc.h"
#define __need_ArgList_t__
#include "alias.h"
#include "alist.h"
#include "array.h"
#include "clock.h"
#include "ctcp.h"
#include "debug.h"
#include "commands.h"
#include "ecdsatool.h"
#include "exec.h"
#include "files.h"
#include "input.h"
#include "ircaux.h"
#include "keys.h"
#include "lastlog.h"
#include "log.h"
#include "names.h"
#include "output.h"
#include "parse.h"
#include "screen.h"
#include "server.h"
#include "status.h"
#include "vars.h"
#include "window.h"
#include "termx.h"
#include "numbers.h"
#include "list.h"
#include "timer.h"
#define need_static_functions
#include "functions.h"
#include "options.h"
#include "words.h"
#include "reg.h"
#include "ifcmd.h"
#include "ssl.h"
#include "levels.h"
#include "extlang.h"
#include "ctcp.h"
#include "cJSON.h"
#include "scrambox.h"

static	char	
	*alias_sent_nick 	(void),
	*alias_recv_nick 	(void), *alias_msg_body 	(void),
	*alias_joined_nick 	(void), *alias_public_nick 	(void),
	*alias_dollar 		(void), *alias_channel 		(void),
	*alias_server 		(void), *alias_query_nick 	(void),
	*alias_target 		(void), *alias_nick 		(void),
	*alias_invite 		(void), *alias_cmdchar 		(void),
	*alias_line 		(void), *alias_away 		(void),
	*alias_oper 		(void), *alias_chanop 		(void),
	*alias_modes 		(void), *alias_buffer 		(void),
	*alias_time 		(void), *alias_version 		(void),
	*alias_currdir 		(void), *alias_current_numeric	(void),
	*alias_server_version 	(void), *alias_show_userhost 	(void),
	*alias_show_realname 	(void), *alias_online 		(void),
	*alias_idle 		(void), *alias_version_str 	(void),
	*alias_banner		(void);

typedef struct
{
	const char *	name;
	char *		(*func) (void);
}	BuiltIns;

static	BuiltIns built_in[] =
{
	{ ".",		alias_sent_nick 	},
	{ ",",		alias_recv_nick 	},
	{ ":",		alias_joined_nick 	},
	{ ";",		alias_public_nick 	},
	{ "$",		alias_dollar 		},
	{ "A",		alias_away 		},
	{ "B",		alias_msg_body 		},
	{ "C",		alias_channel 		},
	{ "E",		alias_idle 		},
	{ "F",		alias_online 		},
	{ "G",		alias_banner		},
	{ "H", 		alias_current_numeric 	},
	{ "I",		alias_invite 		},
	{ "J",		alias_version_str 	},
	{ "K",		alias_cmdchar 		},
	{ "L",		alias_line 		},
	{ "M",		alias_modes 		},
	{ "N",		alias_nick 		},
	{ "O",		alias_oper 		},
	{ "P",		alias_chanop 		},
	{ "Q",		alias_query_nick 	},
	{ "R",		alias_server_version 	},
	{ "S",		alias_server 		},
	{ "T",		alias_target 		},
	{ "U",		alias_buffer 		},
	{ "V",		alias_version 		},
	{ "W",		alias_currdir 		},
	{ "X",		alias_show_userhost 	},
	{ "Y",		alias_show_realname 	},
	{ "Z",		alias_time 		},
	{ 0,	 	NULL 			}
};

/* the 30 "standard" functions */
static	char
	*function_channels 	(char *), 
	*function_connect 	(char *),
	*function_curpos 	(char *), 
	*function_index 	(char *), 
	*function_ischannel 	(char *),
	*function_ischanop 	(char *), 
	*function_left 		(char *),
	*function_listen 	(char *),
	*function_match 	(char *),
	*function_mid 		(char *),
	*function_pid 		(char *),
	*function_ppid 		(char *),
	*function_rand 		(char *),
	*function_right 	(char *),
	*function_rindex 	(char *),
	*function_rmatch 	(char *),
	*function_servers 	(char *),
	*function_srand 	(char *),
	*function_stime 	(char *),
	*function_strip 	(char *),
	*function_tdiff 	(char *),
	*function_tdiff2 	(char *),
	*function_time 		(char *),
	*function_tolower 	(char *),
	*function_toupper 	(char *),
	*function_userhost 	(char *),
	*function_word 		(char *),
	*function_utime		(char *),
	*function_strftime	(char *),

/* the countless "extended" functions */
	*function_abs		(char *),
	*function_acos		(char *),
	*function_asin		(char *),
	*function_atan		(char *),
	*function_acosh		(char *),
	*function_asinh		(char *),
	*function_atanh		(char *),
	*function_after 	(char *),
	*function_afterw 	(char *),
	*function_aliasctl	(char *),
	*function_ascii 	(char *),
	*function_asciiq 	(char *),
	*function_before 	(char *),
	*function_beforew 	(char *),
	*function_bindctl	(char *),
	*function_builtin	(char *),
	*function_ceil		(char *),
	*function_center 	(char *),
	*function_cexist	(char *),
	*function_chankey	(char *),
	*function_channel	(char *),
	*function_channellimit	(char *),
	*function_channelmode	(char *),
	*function_channelsyncing (char *),
	*function_check_code	(char *),
	*function_chmod		(char *),
	*function_chngw 	(char *),
	*function_chop		(char *),
	*function_chops 	(char *),
	*function_chr 		(char *),
	*function_chrq 		(char *),
	*function_cipher	(char *),
	*function_close 	(char *),
	*function_cofilter	(char *),
	*function_corfilter	(char *),
	*function_common 	(char *),
	*function_convert 	(char *),
	*function_copattern 	(char *),
	*function_corpattern 	(char *),
	*function_cos		(char *),
	*function_cosh		(char *),
	*function_count		(char *),
	*function_curcmd	(char *),
	*function_currchans	(char *),
	*function_dbmctl	(char *),
	*function_deuhc		(char *),
	*function_diff 		(char *),
	*function_eof 		(char *),
	*function_epic		(char *),
	*function_error		(char *),
	*function_exec		(char *),
	*function_execctl	(char *),
	*function_exp		(char *),
	*function_fnexist	(char *),
	*function_fexist 	(char *),
	*function_filter 	(char *),
	*function_findw		(char *),
	*function_findws	(char *),
	*function_fix_arglist	(char *),
        *function_fix_width     (char *),
	*function_floor		(char *),
	*function_fromw 	(char *),
	*function_fsize	 	(char *),
	*function_ftime		(char *),
	*function_ftruncate 	(char *),
	*function_functioncall	(char *),
	*function_geom		(char *),
	*function_getcap	(char *),
	*function_getcommands	(char *),
	*function_getenv	(char *),
	*function_getfunctions	(char *),
	*function_getgid	(char *),
	*function_getlogin	(char *),
	*function_getopt	(char *),
	*function_getpgrp	(char *),
	*function_getserial	(char *),
	*function_getset	(char *),
	*function_getsets	(char *),
	*function_getuid	(char *),
	*function_glob		(char *),
	*function_hash_32bit	(char *),
#if 0
	*function_help_topics	(char *),
#endif
	*function_hex		(char *),
	*function_hookctl	(char *),
	*function_iconvctl	(char *),
	*function_idle		(char *),
	*function_indextoword	(char *),
	*function_info		(char *),
	*function_insert 	(char *),
	*function_insertw 	(char *),
	*function_iptolong	(char *),
	*function_iptoname 	(char *),
	*function_irclib	(char *),
	*function_is8bit 	(char *),
	*function_isalpha 	(char *),
	*function_isaway	(char *),
	*function_ischanvoice	(char *),
	*function_isconnected	(char *),
	*function_iscurchan	(char *),
	*function_isdigit 	(char *),
	*function_isdisplaying	(char *),
	*function_isencrypted	(char *),
	*function_isfilevalid	(char *),
	*function_ishalfop	(char *),
	*function_isnumber	(char *),
	*function_isutf8	(char *),
	*function_jn		(char *),
	*function_joinstr	(char *),
	*function_jot 		(char *),
	*function_json_error	(char *),
	*function_json_explode	(char *),
	*function_json_implode	(char *),
	*function_jsontest	(char *),
	*function_key 		(char *),
	*function_killpid	(char *),
	*function_leftpc	(char *),
	*function_leftw 	(char *),
	*function_levelctl	(char *),
	*function_levelwindow	(char *),
	*function_loadinfo	(char *),
	*function_log		(char *),
	*function_log10		(char *),
	*function_logctl	(char *),
	*function_longtoip	(char *),
	*function_mask		(char *),
	*function_maxlen	(char *),
	*function_metric_time	(char *),
	*function_midw 		(char *),
	*function_mkdir		(char *),
	*function_mktime	(char *),
	*function_msar		(char *),
	*function_nametoip 	(char *),
	*function_nochops 	(char *),
	*function_nohighlight	(char *),
	*function_notifywindows	(char *),
	*function_notw 		(char *),
	*function_numlines	(char *),
	*function_numonchannel 	(char *),
	*function_numsort	(char *),
	*function_numwords 	(char *),
	*function_onchannel 	(char *),
	*function_open 		(char *),
	*function_outputinfo	(char *),
	*function_pad		(char *),
	*function_pattern 	(char *),
	*function_pass		(char *),
	*function_pbkdf2	(char *),
	*function_pledge	(char *),
#ifdef HAVE_PYTHON
	*function_pydirect	(char *),
	*function_python	(char *),
#endif
	*function_prefix	(char *),
	*function_printlen	(char *),
	*function_querywin	(char *),
	*function_qword		(char *),
	*function_randread	(char *),
	*function_read 		(char *),
	*function_realpath	(char *),
	*function_regcomp	(char *),
	*function_regcomp_cs	(char *),
	*function_regexec	(char *),
	*function_regerror	(char *),
	*function_regfree	(char *),
	*function_regmatches	(char *),
	*function_remw 		(char *),
	*function_remws		(char *),
	*function_rename 	(char *),
	*function_repeat	(char *),
	*function_rest		(char *),
	*function_restw 	(char *),
	*function_reverse 	(char *),
	*function_revw 		(char *),
	*function_rewind	(char *),
	*function_rgb		(char *),
	*function_rfilter 	(char *),
	*function_rightw 	(char *),
	*function_rmdir 	(char *),
	*function_rpattern 	(char *),
	*function_rsubstr	(char *),
	*function_sar 		(char *),
	*function_seek		(char *),
	*function_sequence_point (char *),
	*function_server_version (char *),
	*function_serverctl	(char *),
	*function_servports	(char *),
	*function_serverwin	(char *),
	*function_sin		(char *),
	*function_sinh		(char *),
	*function_skip		(char *),
	*function_sort		(char *),
	*function_sortby	(char *),
	*function_split 	(char *),
	*function_splitw	(char *),
	*function_splice 	(char *),
	*function_ssl		(char *),
	*function_startupfile	(char *),
	*function_stat		(char *),
	*function_status	(char *),
	*function_stricmp	(char *),
	*function_stripansi	(char *),
	*function_stripansicodes(char *),
	*function_stripc 	(char *),
	*function_stripcrap	(char *),
	*function_strlen	(char *),
	*function_strptime	(char *),
	*function_strtol	(char *),
	*function_substr	(char *),
	*function_symbolctl	(char *),
	*function_tags		(char *),
	*function_tan		(char *),
	*function_tanh		(char *),
	*function_tell		(char *),
	*function_timerctl	(char *),
	*function_tobase	(char *),
	*function_token		(char *),
        *function_tow		(char *),
	*function_translate 	(char *),
	*function_truncate 	(char *),
	*function_ttyname	(char *),
	*function_twiddle	(char *),
	*function_umask		(char *),
	*function_umode		(char *),
	*function_uname		(char *),
	*function_unicode	(char *),
	*function_uniq		(char *),
	*function_unlink 	(char *),
	*function_unsplit	(char *),
	*function_unveil	(char *),
	*function_uuid4		(char *),
	*function_which 	(char *),
	*function_winchan	(char *),
	*function_windowctl	(char *),
	*function_wordtoindex	(char *),
	*function_write 	(char *),
	*function_writeb	(char *),
	*function_xform		(char *),
	*function_yn		(char *),
	*function_cp437test	(char *);

char	*wrapper_pattern	(char *, int),
	*wrapper_rpattern	(char *, int);

char
	*function_cparse	(char *),
	*function_push		(char *),
	*function_pop		(char *),
	*function_shift		(char *),
        *function_unshift	(char *),
	*function_shiftbrace	(char *);

typedef char *(bf) (char *);
typedef struct
{
	const char	*name;
	bf 		*func;
}	BuiltInFunctions;

/* 
 * This is the built-in function list.  This list *must* be sorted because
 * it is binary searched.   See the code for each function to see how it
 * is used.  Or see the help files.  Or see both.  Oh heck.  Look at the code
 * and see how it REALLY works, regardless of the documentation >;-)
 */
static BuiltInFunctions	built_in_functions[] =
{
	{ "ABS",		function_abs		},
	{ "ACOS",		function_acos		},
	{ "ACOSH",		function_acosh		},
	{ "AFTER",              function_after 		},
	{ "AFTERW",             function_afterw 	},
	{ "ALIASCTL",		function_aliasctl	},
	{ "ASCII",		function_ascii 		},
	{ "ASCIIQ",		function_asciiq 	},
	{ "ASIN",		function_asin		},
	{ "ASINH",		function_asinh		},
	{ "ATAN",		function_atan		},
	{ "ATANH",		function_atanh		},
	{ "BEFORE",             function_before 	},
	{ "BEFOREW",            function_beforew 	},
	{ "BINDCTL",		function_bindctl	},
	{ "BUILTIN_EXPANDO",	function_builtin	},
	{ "CEIL",		function_ceil	 	},
	{ "CENTER",		function_center 	},
	{ "CEXIST",		function_cexist		},
	{ "CHANKEY",		function_chankey	},
	{ "CHANLIMIT",		function_channellimit	},
	{ "CHANMODE",		function_channelmode	},
	{ "CHANNEL",		function_channel	},
	{ "CHANUSERS",		function_onchannel 	},
	{ "CHANWIN",		function_winchan	},
	{ "CHANSYNCING",	function_channelsyncing },
	{ "CHECK_CODE",		function_check_code	},
	{ "CHMOD",		function_chmod		},
	{ "CHNGW",              function_chngw 		},
	{ "CHOP",		function_chop		},
	{ "CHOPS",              function_chops 		},
	{ "CHR",		function_chr 		},
	{ "CHRQ",		function_chrq 		},
	{ "CIPHER",		function_cipher		},
	{ "CLOSE",		function_close 		},
	{ "COFILTER",		function_cofilter	},
	{ "COMMON",             function_common 	},
	{ "CONNECT",		function_connect 	},
	{ "CONVERT",		function_convert 	},
	{ "COPATTERN",          function_copattern 	},
	{ "CORFILTER",		function_corfilter	},
	{ "CORPATTERN",		function_corpattern 	},
	{ "COS",		function_cos		},
	{ "COSH",		function_cosh		},
	{ "COUNT",		function_count		},
	{ "CP437TEST",		function_cp437test	},
	{ "CPARSE",		function_cparse		},
	{ "CTCPCTL",		function_ctcpctl	},
	{ "CURCMD",		function_curcmd		},
	{ "CURPOS",		function_curpos 	},
	{ "CURRCHANS",		function_currchans	},
	{ "DBMCTL",		function_dbmctl		},
	{ "DELARRAY",           function_delarray 	},
	{ "DELITEM",            function_delitem	},
	{ "DELITEMS",           function_delitems	},
	{ "DEUHC",		function_deuhc		},
	{ "DIFF",               function_diff 		},
	{ "ECDSATOOL",		function_ecdsatool	},
	{ "ENCODINGCTL",	function_encodingctl	},
	{ "EOF",		function_eof 		},
	{ "EPIC",		function_epic		},
	{ "EXEC",		function_exec		},
	{ "EXECCTL",		function_execctl	},
	{ "EXP",		function_exp		},
	{ "FERROR",		function_error		},
	{ "FEXIST",             function_fexist 	},
	{ "FILTER",             function_filter 	},
	{ "FINDITEM",		function_finditem 	},
	{ "FINDITEMS",		function_finditems 	},
	{ "FINDW",		function_findw		},
	{ "FINDWS",		function_findws		},
	{ "FIX_ARGLIST",	function_fix_arglist	},
        { "FIX_WIDTH",          function_fix_width      },
	{ "FLOOR",		function_floor		},
	{ "FNEXIST",		function_fnexist	},
	{ "FREWIND",		function_rewind		},
	{ "FROMW",              function_fromw 		},
	{ "FSEEK",		function_seek		},
	{ "FSIZE",		function_fsize		},
	{ "FSKIP",		function_skip		},
	{ "FTELL",		function_tell		},
	{ "FTIME",		function_ftime		},
	{ "FTRUNCATE",		function_ftruncate 	},
	{ "FUNCTIONCALL",	function_functioncall	},
	{ "GEOM",		function_geom		},
	{ "GETARRAYS",          function_getarrays 	},
	{ "GETCAP",		function_getcap		},
	{ "GETCOMMANDS",	function_getcommands	},
	{ "GETENV",		function_getenv		},
	{ "GETFUNCTIONS",	function_getfunctions	},
	{ "GETGID",		function_getgid		},
	{ "GETITEM",            function_getitem 	},
	{ "GETLOGIN",		function_getlogin	},
	{ "GETMATCHES",         function_getmatches 	},
	{ "GETOPT",		function_getopt		},
	{ "GETPGRP",		function_getpgrp	},
	{ "GETRMATCHES",        function_getrmatches 	},
	{ "GETSERIAL",		function_getserial	},
	{ "GETSET",		function_getset		},
	{ "GETSETS",		function_getsets	},
	{ "GETTMATCH",		function_gettmatch	},
	{ "GETUID",		function_getuid		},
	{ "GLOB",		function_glob		},
	{ "HASH_32BIT",		function_hash_32bit	},
#if 0
	{ "HELP_TOPICS",	function_help_topics	},
#endif
	{ "HEX",		function_hex		},
	{ "HOOKCTL",		function_hookctl	},
	{ "ICONVCTL",		function_iconvctl	},
	{ "IDLE",		function_idle		},
	{ "IFINDFIRST",		function_ifindfirst 	},
	{ "IFINDITEM",		function_ifinditem	},
	{ "IFINDITEMS",		function_ifinditems	},
	{ "IGETITEM",           function_igetitem 	},
	{ "IGETMATCHES",	function_igetmatches	},
	{ "IGETRMATCHES",	function_igetrmatches	},
	{ "INDEX",		function_index 		},
	{ "INDEXTOITEM",        function_indextoitem 	},
	{ "INDEXTOWORD",	function_indextoword	},
	{ "INFO",		function_info		},
	{ "INPUTCTL",		function_inputctl	},
	{ "INSERT",		function_insert 	},
	{ "INSERTW",            function_insertw 	},
	{ "IPTOLONG",		function_iptolong	},
	{ "IPTONAME",		function_iptoname 	},
	{ "IRCLIB",		function_irclib		},
	{ "IS8BIT",		function_is8bit 	},
	{ "ISALPHA",		function_isalpha 	},
	{ "ISAWAY",		function_isaway		},
	{ "ISCHANNEL",		function_ischannel 	},
	{ "ISCHANOP",		function_ischanop 	},
	{ "ISCHANVOICE",	function_ischanvoice	},
	{ "ISCONNECTED",	function_isconnected	},
	{ "ISCURCHAN",		function_iscurchan	},
	{ "ISDIGIT",		function_isdigit 	},
	{ "ISDISPLAYING",	function_isdisplaying	},
	{ "ISENCRYPTED",	function_isencrypted	},
	{ "ISFILEVALID",	function_isfilevalid	},
	{ "ISHALFOP",		function_ishalfop	},
	{ "ISNUMBER",		function_isnumber	},
	{ "ISUTF8",		function_isutf8		},
	{ "ITEMTOINDEX",        function_itemtoindex 	},
	{ "JN",			function_jn		},
	{ "JOINSTR",		function_joinstr	},
	{ "JOT",                function_jot 		},
	{ "JSON_ERROR",         function_json_error 	},
	{ "JSON_EXPLODE",       function_json_explode 	},
	{ "JSON_IMPLODE",       function_json_implode 	},
	{ "JSONTEST",       	function_jsontest 	},
	{ "KEY",                function_key 		},
	{ "KILLPID",		function_killpid	},
	{ "LASTLOG",		function_lastlog	}, /* lastlog.h */
	{ "LEFT",		function_left 		},
	{ "LEFTPC",		function_leftpc		},
	{ "LEFTW",              function_leftw 		},
	{ "LEVELCTL",		function_levelctl	},
	{ "LEVELWINDOW",	function_levelwindow	},
	{ "LINE",		function_line		}, /* lastlog.h */
	{ "LISTARRAY",		function_listarray	},
	{ "LISTEN",		function_listen 	},
	{ "LOADINFO",		function_loadinfo	},
	{ "LOG",		function_log		},
	{ "LOG10",		function_log10		},
	{ "LOGCTL",		function_logctl		}, /* logfiles.h */
	{ "LONGTOIP",		function_longtoip	},
	{ "MASK",		function_mask		},
	{ "MATCH",		function_match 		},
	{ "MATCHITEM",          function_matchitem 	},
	{ "MAXLEN",		function_maxlen		},
	{ "METRIC_TIME",	function_metric_time	},
	{ "MID",		function_mid 		},
	{ "MIDW",               function_midw 		},
	{ "MKDIR",		function_mkdir		},
	{ "MKTIME",		function_mktime		},
	{ "MSAR",		function_msar		},
	{ "MYCHANNELS",		function_channels 	},
	{ "MYSERVERS",		function_servers 	},
	{ "NAMETOIP",		function_nametoip 	},
	{ "NOCHOPS",            function_nochops 	},
	{ "NOHIGHLIGHT",	function_nohighlight	},
	{ "NOTIFYWINDOWS",	function_notifywindows	},
	{ "NOTW",               function_notw 		},
	{ "NUMARRAYS",          function_numarrays 	},
	{ "NUMITEMS",           function_numitems 	},
	{ "NUMLINES",		function_numlines	},
	{ "NUMONCHANNEL",	function_numonchannel 	},
	{ "NUMSORT",		function_numsort	},
	{ "NUMWORDS",		function_numwords	},
	{ "ONCHANNEL",          function_onchannel 	},
	{ "OPEN",		function_open 		},
	{ "OUTPUTINFO",		function_outputinfo	},
	{ "PAD",		function_pad		},
	{ "PASS",		function_pass		},
	{ "PATTERN",		function_pattern	},
	{ "PBKDF2",		function_pbkdf2		},
	{ "PLEDGE",		function_pledge		},
#ifdef HAVE_PYTHON
	{ "PYDIRECT",		function_pydirect	},
	{ "PYTHON",		function_python		},
#endif
	{ "PID",		function_pid 		},
	{ "POP",		function_pop 		},
	{ "PPID",		function_ppid 		},
	{ "PREFIX",		function_prefix		},
	{ "PRINTLEN",		function_printlen	},
	{ "PUSH",		function_push 		},
	{ "QUERYWIN",		function_querywin	},
	{ "QWORD",		function_qword		},
	{ "RAND",		function_rand 		},
	{ "RANDREAD",		function_randread	},
	{ "READ",		function_read 		},
	{ "REALPATH",		function_realpath	},
	{ "REGCOMP",		function_regcomp	},
	{ "REGCOMP_CS",		function_regcomp_cs	},
	{ "REGERROR",		function_regerror	},
	{ "REGEXEC",		function_regexec	},
	{ "REGFREE",		function_regfree	},
	{ "REGMATCHES",		function_regmatches	},
	{ "REMW",               function_remw 		},
	{ "REMWS",		function_remws		},
	{ "RENAME",		function_rename 	},
	{ "REPEAT",		function_repeat		},
	{ "REST",		function_rest		},
	{ "RESTW",              function_restw 		},
	{ "REVERSE",            function_reverse 	},
	{ "REVW",               function_revw 		},
	{ "RFILTER",            function_rfilter 	},
	{ "RGB",		function_rgb		},
	{ "RIGHT",		function_right 		},
	{ "RIGHTW",             function_rightw 	},
	{ "RINDEX",		function_rindex 	},
	{ "RMATCH",		function_rmatch 	},
	{ "RMATCHITEM",         function_rmatchitem 	},
	{ "RMDIR",		function_rmdir 		},
	{ "RPATTERN",           function_rpattern 	},
	{ "RSUBSTR",		function_rsubstr	},
	{ "SAR",		function_sar 		},
	{ "SCRAMBOX",		function_scrambox	}, /* scrambox.c */
	{ "SEQUENCE_POINT",	function_sequence_point	},
	{ "SERVERCTL",		function_serverctl	},
	{ "SERVERWIN",		function_serverwin	},
	{ "SERVPORTS",		function_servports	},
	{ "SETITEM",            function_setitem 	},
	{ "SHIFT",		function_shift 		},
	{ "SHIFTBRACE",		function_shiftbrace	},
	{ "SIN",		function_sin		},
	{ "SINH",		function_sinh		},
	{ "SORT",		function_sort		},
	{ "SORTBY",		function_sortby		},
	{ "SPLICE",		function_splice 	},
	{ "SPLIT",		function_split 		},
	{ "SPLITW",		function_splitw 	},
	{ "SRAND",		function_srand 		},
	{ "SSL",		function_ssl		},
	{ "STARTUPFILE",	function_startupfile	},
	{ "STAT",		function_stat		},
	{ "STATUS",		function_status		},
	{ "STATUS_ONEOFF",	function_status_oneoff	},
	{ "STIME",		function_stime 		},
	{ "STRFTIME",		function_strftime	},
	{ "STRICMP",		function_stricmp	},
	{ "STRIP",		function_strip 		},
	{ "STRIPANSI",		function_stripansi	},
	{ "STRIPANSICODES",	function_stripansicodes },
	{ "STRIPC",		function_stripc		},
	{ "STRIPCRAP",		function_stripcrap	},
	{ "STRLEN",		function_strlen		},
	{ "STRPTIME",		function_strptime	},
	{ "STRTOL",		function_strtol		},
	{ "SUBSTR",		function_substr		},
	{ "SYMBOLCTL",		function_symbolctl	},
	{ "TAGS",		function_tags		},
	{ "TAN",		function_tan		},
	{ "TANH",		function_tanh		},
	{ "TDIFF",		function_tdiff 		},
	{ "TDIFF2",		function_tdiff2 	},
	{ "TIME",		function_time 		},
	{ "TIMERCTL",		function_timerctl	},
	{ "TOBASE",		function_tobase 	},
	{ "TOKEN",		function_token		},
        { "TOLOWER",		function_tolower 	},
	{ "TOUPPER",		function_toupper 	},
	{ "TOW",                function_tow 		},
	{ "TR",			function_translate 	},
	{ "TRUNC",		function_truncate 	},
	{ "TTYNAME",		function_ttyname	},
	{ "TWIDDLE",		function_twiddle	},
	{ "UMASK",		function_umask		},
	{ "UNAME",		function_uname		},
	{ "UNICODE",		function_unicode 	},
	{ "UNIQ",		function_uniq		},
	{ "UNLINK",		function_unlink 	},
	{ "UNSHIFT",		function_unshift 	},
	{ "UNSPLIT",		function_unsplit	},
	{ "UNVEIL",		function_unveil		},
	{ "USERHOST",		function_userhost 	},
	{ "USERMODE",		function_umode		},
	{ "USETITEM",           function_usetitem 	},
	{ "UTIME",		function_utime	 	},
	{ "UUID4",		function_uuid4		},
	{ "VERSION",		function_server_version },
	{ "WHICH",		function_which 		},
	{ "WINCHAN",		function_winchan	},
	{ "WINDOWCTL",		function_windowctl	},
	{ "WORD",		function_word 		},
	{ "WORDTOINDEX",	function_wordtoindex	},
	{ "WRITE",		function_write 		},
	{ "WRITEB",		function_writeb		},
	{ "XDEBUG",		function_xdebug		},
	{ "XFORM",		function_xform		},
	{ "YN",			function_yn		},
	{ (char *) 0,		NULL }
};

void	init_expandos (void)
{
	int	i;

	for (i = 0; built_in[i].name; i++)
		add_builtin_expando(built_in[i].name, built_in[i].func);
}

void	init_functions (void)
{
	int	i;

	for (i = 0; built_in_functions[i].name; i++)
		add_builtin_func_alias(built_in_functions[i].name, built_in_functions[i].func);
}


/*
 * call_function has changed a little bit.  Now we take the entire call
 * including args in the paren list.  This is a bit more convenient for 
 * the callers, since there are a bunch of them and all of them seperately
 * handling extracting the args is just a pain in the butt.
 */
char	*call_function (char *name, const char *args)
{
	char	*tmp;
	char	*result = (char *) 0;
	char	*debug_copy = (char *) 0;
	char	*lparen;
	int	debugging;
	size_t	size;
	char *	buf;
	const char *	alias;
	char *	(*func) (char *) = NULL;
	void *	arglist = NULL;
	size_t	type;
	char *	str = NULL;

	debugging = get_int_var(DEBUG_VAR);

	if ((lparen = strchr(name, '(')))
	{
		ssize_t	span;

		if ((span = MatchingBracket(lparen + 1, '(', ')')) >= 0)
			lparen[1 + span] = 0;
		else
			yell("Unmatched lparen in function call [%s]", name);

		*lparen++ = 0;
	}
	else
		lparen = endstr(name);

	upper(name);
	type = strspn(name, ":");
	name += type;

	str = remove_brackets(name, args);
	alias = get_func_alias(str, &arglist, &func);

	if ((type == 0 && (!func && !alias)) ||
	    (type == 1 && !alias) ||
	    (type == 2 && !func))
	{
	    debug(DEBUG_UNKNOWN, "Function call to non-existant alias [%s]", str);
	    debug(DEBUG_FUNCTIONS, "Function %s(%s) returned ", str, lparen);
	    new_free(&str);
            return malloc_strdup(empty_string);
        }

	tmp = expand_alias(lparen, args);
	debug_copy = LOCAL_COPY(tmp);

	if (func && type != 1)
		result = func(tmp);
	else if (alias && type != 2)
		result = call_user_function(str, alias, tmp, arglist);

	size = strlen(str) + strlen(debug_copy) + 15;
	buf = (char *)alloca(size);
	snprintf(buf, size, "$%s(%s)", str, debug_copy);
	MUST_BE_MALLOCED(result, buf);

	if (debugging & DEBUG_FUNCTIONS)
		privileged_yell("Function %s(%s) returned %s", 
					str, debug_copy, result);

	new_free(&str);
	new_free(&tmp);
	return result;
}

static int	func_exist (char *command)
{
	char *	name;
	char *	(*func) (char *);

	if (!command || !*command)
		return 0;

	name = LOCAL_COPY(command);
	upper(name);

	get_func_alias(name, NULL, &func);
	if (func == NULL)
		return 0;
	return 1;
}

/*
 * Convert a json object string into arguments as described by 'kwargs'.
 */
int	parse_kwargs (struct kwargs *kwargs, const char *input)
{
	cJSON *	json;
	size_t	error_length = 0;

	if (!(json = cJSON_Parse(input, 0, &error_length)))
	{
		yell("Error before: %s\n", input + error_length);
		return -1;
	}

	while (kwargs && kwargs->kwarg)
	{
		cJSON *		value;

		value = cJSON_GetObjectItem(json, kwargs->kwarg);
		if (kwargs->type == KWARG_TYPE_STRING)
		{
			if (cJSON_IsInvalid(value))
			{
				malloc_strcpy((char **)kwargs->data, empty_string);
			}
			else if (cJSON_IsFalse(value))
			{
				malloc_strcpy((char **)kwargs->data, zero);
			}
			else if (cJSON_IsTrue(value))
			{
				malloc_strcpy((char **)kwargs->data, one);
			}
			else if (cJSON_IsNull(value))
			{
				malloc_strcpy((char **)kwargs->data, empty_string);
			}
			else if (cJSON_IsNumber(value))
			{
				malloc_strcpy((char **)kwargs->data, cJSON_GetValueAsString(value));
			}
			else if (cJSON_IsString(value) && (value->valuestring != NULL))
			{
				malloc_strcpy((char **)kwargs->data, value->valuestring);
			}
			else if (cJSON_IsArray(value))
			{
				malloc_strcpy((char **)kwargs->data, "<unsupported array>");
			}
			else if (cJSON_IsObject(value))
			{
				malloc_strcpy((char **)kwargs->data, "<unsupported dict>");
			}
			else if (kwargs->required)
				say("kwarg %s not found or was invalid", kwargs->kwarg);
		}
		if (kwargs->type == KWARG_TYPE_INTEGER)
		{
			if (cJSON_IsInvalid(value))
			{
				*(intmax_t *)kwargs->data = 0;
			}
			else if (cJSON_IsFalse(value))
			{
				*(intmax_t *)kwargs->data = 0;
			}
			else if (cJSON_IsTrue(value))
			{
				*(intmax_t *)kwargs->data = 1;
			}
			else if (cJSON_IsNull(value))
			{
				*(intmax_t *)kwargs->data = 0;
			}
			else if (cJSON_IsNumber(value))
			{
				*(intmax_t *)kwargs->data = (intmax_t)value->valuedouble;
			}
			else if (cJSON_IsString(value) && (value->valuestring != NULL))
			{
				char *end = NULL;
				*(intmax_t *)kwargs->data = (intmax_t)strtoimax(value->valuestring, &end, 0);
			}
			else if (cJSON_IsArray(value))
			{
				*(intmax_t *)kwargs->data = 0;
			}
			else if (cJSON_IsObject(value))
			{
				*(intmax_t *)kwargs->data = 0;
			}
			else if (kwargs->required)
				say("kwarg %s not found or was invalid", kwargs->kwarg);
		}
		if (kwargs->type == KWARG_TYPE_NUMBER)
		{
			if (cJSON_IsInvalid(value))
			{
				*(long double *)kwargs->data = 0;
			}
			else if (cJSON_IsFalse(value))
			{
				*(long double *)kwargs->data = 0;
			}
			else if (cJSON_IsTrue(value))
			{
				*(long double *)kwargs->data = 1;
			}
			else if (cJSON_IsNull(value))
			{
				*(long double *)kwargs->data = 0;
			}
			else if (cJSON_IsNumber(value))
			{
				*(long double *)kwargs->data = (long double)value->valuedouble;
			}
			else if (cJSON_IsString(value) && (value->valuestring != NULL))
			{
				char *end = NULL;
				*(long double *)kwargs->data = (long double)strtod(value->valuestring, &end);
			}
			else if (cJSON_IsArray(value))
			{
				*(long double *)kwargs->data = 0;
			}
			else if (cJSON_IsObject(value))
			{
				*(long double *)kwargs->data = 0;
			}
			else if (kwargs->required)
				say("kwarg %s not found or was invalid", kwargs->kwarg);
		}
		if (kwargs->type == KWARG_TYPE_BOOL)
		{
			if (cJSON_IsInvalid(value))
			{
				*(int *)kwargs->data = 0;
			}
			else if (cJSON_IsFalse(value))
			{
				*(int *)kwargs->data = 0;
			}
			else if (cJSON_IsTrue(value))
			{
				*(int *)kwargs->data = 1;
			}
			else if (cJSON_IsNull(value))
			{
				*(int *)kwargs->data = 0;
			}
			else if (cJSON_IsNumber(value))
			{
				if (value->valuedouble)
					*(int *)kwargs->data = 1;
				else
					*(int *)kwargs->data = 0;
			}
			else if (cJSON_IsString(value))
			{
				if (!value->valuestring || !*value->valuestring)
					*(int *)kwargs->data = 0;
				else if (!my_stricmp(value->valuestring, zero))
					*(int *)kwargs->data = 0;
				else
					*(int *)kwargs->data = 1;
			}
			else if (cJSON_IsArray(value))
			{
				*(int *)kwargs->data = 0;
			}
			else if (cJSON_IsObject(value))
			{
				*(int *)kwargs->data = 0;
			}
			else if (kwargs->required)
				say("kwarg %s not found or was invalid", kwargs->kwarg);
		}

		kwargs++;
	}
	cJSON_DeleteItem(&json);
	return 0;
}


/* built in expando functions */
static	char	*alias_line 		(void) { return malloc_strdup(get_input()); }
static	char	*alias_buffer 		(void) { return malloc_strdup(cut_buffer); }
static	char	*alias_time 		(void) { return malloc_strdup(get_clock()); }
static	char	*alias_dollar 		(void) { return malloc_strdup("$"); }
static	char	*alias_nick 		(void) { return malloc_strdup((get_window_server(0) != NOSERV) ? get_server_nickname(get_window_server(0)) : empty_string); }
static	char	*alias_away 		(void) { return malloc_strdup(get_server_away_message(from_server)); }
static  char    *alias_sent_nick        (void) { return malloc_strdup(coalesce(get_server_sent_nick(from_server), empty_string)); }
static  char    *alias_recv_nick        (void) { return malloc_strdup(coalesce(get_server_recv_nick(from_server), empty_string)); }
static  char    *alias_msg_body         (void) { return malloc_strdup(coalesce(get_server_sent_body(from_server), empty_string)); }
static  char    *alias_joined_nick      (void) { return malloc_strdup(coalesce(get_server_joined_nick(from_server), empty_string)); }
static  char    *alias_public_nick      (void) { return malloc_strdup(coalesce(get_server_public_nick(from_server), empty_string)); }
static  char    *alias_show_realname 	(void) { 
	return malloc_strdup(
		(get_window_server(0) != NOSERV) ? 
		get_server_realname(get_window_server(0)) : 
		empty_string); }
static	char	*alias_version_str 	(void) { return malloc_strdup(irc_version); }
static  char    *alias_invite           (void) { return malloc_strdup(coalesce(get_server_invite_channel(from_server), empty_string)); }
static	char	*alias_oper 		(void) { return malloc_strdup((from_server != -1) ? get_server_operator(from_server) ?  get_string_var(STATUS_OPER_VAR) : empty_string : empty_string); }
static	char	*alias_version 		(void) { return malloc_strdup(internal_version); }
static  char    *alias_show_userhost 	(void) { return malloc_strdup(get_server_userhost(from_server)); }
static  char    *alias_online 		(void) { return malloc_sprintf(NULL, INTMAX_FORMAT, (intmax_t)start_time.tv_sec); }
static  char    *alias_idle 		(void) { return malloc_sprintf(NULL, INTMAX_FORMAT, (intmax_t)time(NULL) - idle_time.tv_sec); }
static	char	*alias_current_numeric	(void) { return malloc_sprintf(NULL, "%03d", current_numeric()); }
static	char	*alias_banner		(void) { return malloc_strdup(banner()); }

static	char	*alias_currdir  	(void)
{
	char 	*tmp;

	/* XXX Clang made me do it. */
	if (!(tmp = (char *)new_malloc(PATH_MAX+1)))
		RETURN_EMPTY;
	if (!getcwd(tmp, PATH_MAX))
		*tmp = 0;
	return tmp;
}

static	char	*alias_channel 		(void) 
{ 
	return malloc_strdup(coalesce(get_window_echannel(0), zero));
}

static	char	*alias_server 		(void)
{
	int	i;

	if ((i = parsing_server_index) == NOSERV)
		if ((i = get_window_server(0)) == NOSERV)
			RETURN_EMPTY;

	return malloc_strdup(get_server_itsname(i));
}

static	char	*alias_query_nick 	(void)
{
	return malloc_strdup(coalesce(get_window_equery(0), empty_string));
}

static	char	*alias_target 		(void)
{
	return malloc_strdup(coalesce(get_window_target(0), empty_string));
}

static	char	*alias_cmdchar 		(void)
{
	const char *	cmdchars;
	char *		retval;

	cmdchars = coalesce(get_string_var(CMDCHARS_VAR), DEFAULT_CMDCHARS);

	retval = new_malloc(2);
	retval[0] = *cmdchars;
	retval[1] = 0;
	return retval;
}

static	char	*alias_chanop 		(void)
{
	const char	*tmp;

	if (!(tmp = get_window_echannel(0)))
		RETURN_EMPTY;
	if (!get_channel_oper(tmp, get_window_server(0)))
		RETURN_EMPTY;
	RETURN_STR("@");
}

static	char	*alias_modes 		(void)
{
	const char	*tmp;

	if (!(tmp = get_window_echannel(0)))
		RETURN_EMPTY;
	return malloc_strdup(coalesce(get_channel_mode(tmp, get_window_server(0)), empty_string));
}

static	char	*alias_server_version  (void)
{
	int s = from_server;

	if (s == NOSERV)
	{
		if (primary_server == NOSERV)
			RETURN_EMPTY;
		s = primary_server;
	}

	return malloc_strdup(coalesce(get_server_version_string(s), empty_string));
}


/* * * * * */
/* 
 * Built-in Functions
 *
 * Of note:
 *	Integers (GET_INT_ARG()) are always (intmax_t)
 */

/* 
 * $left(number:integer text:string) -> string
 *
 * Happy path:
 *	It returns the left (initial) <number>th  code points in <text>
 *
 * Specified errors (return the empty string)
 *	- If <number> or <text> is omitted
 *	- If <number> is not a positive number
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <text> is not a well formed utf8 string, how things get counted is unspecified.
 *
 * Sharp edges/quirks/implementation details:
 *	- The difference bewteen $[10]foo and $left(10 foo) is the former is padded
 *	  and the latter is not.
 *	- The difference between $leftpc(10 $foo) and $left(10 $foo) is $left() counts
 *	  all characters, even the ones that aren't printable.  $leftpc() is VERY
 *	  expensive, so most people use $left() unless they think there will be 
 *	  unprintable characters.
 *
 * Example:
 * 	$left(5 the quick brown frog) returns "the q"
 */
BUILT_IN_FUNCTION(function_left, input)
{
	/* * */
	intmax_t	number;		/* The number of CPs to retain */
	char *		text;		/* The string to work on */

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "number", KWARG_TYPE_INTEGER, &number, 1 },
			{ "text", KWARG_TYPE_STRING, &text, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		number = -1;
		text = NULL;
		parse_kwargs(kwargs, input);
		/* XXX I do not like this at all */
		if (text)
		{
			char *kwtext = text;
			text = LOCAL_COPY(kwtext);
			new_free(&kwtext);
		}
	}
	else
	{
		GET_INT_ARG(number, input);
		text = input;
	}

	if (number <= 0)
		RETURN_EMPTY;
	/* gcc14 -fanalyzer made me do it. how bogus */
	if (text == NULL)
		RETURN_EMPTY;
	RETURN_IF_EMPTY(text);


	/* * */
	int		count,		/* How many we've copied so far */
			code_point;	/* The current CP we're working on */
	char *		s;		/* Pointer at next CP */
	ptrdiff_t	offset;


	/* Return the whole string if it's "short" */
	if (number >= quick_code_point_count(text))
		RETURN_STR(text);

	count = 0;
	s = text;
	while ((code_point = next_code_point2(s, &offset, 0)))
	{
		/* Invalid CPs count as 1, + we skip them. */
		if (code_point == -1)
			s++;
		else
			s += offset;

		if (++count >= number)
			break;
	}

	/* Chop the string off here */
	*s = 0;
	RETURN_STR(text);
}

/* 
 * $right(number:integer text:string) -> string
 *
 * Happy path:
 *	It returns the right (final) <number>th  code points in <text>
 *
 * Specified errors (return the empty string)
 *	- If <number> or <text> is omitted
 *	- If <number> is not a positive number
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <text> is not a well formed utf8 string, how things get counted is unspecified.
 *
 * Sharp edges/quirks/implementation details:
 *	- This function should use previous_code_point() like $rest() does.
 *
 * Example:
 * 	$right(5 the quick brown frog) returns " frog"
 */
BUILT_IN_FUNCTION(function_right, input)
{
	/* * */
	intmax_t	number;		/* The number of CPs to retain */
	char *		text;		/* The string to work on */

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "number", KWARG_TYPE_INTEGER, &number, 1 },
			{ "text", KWARG_TYPE_STRING, &text, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		number = -1;
		text = NULL;
		parse_kwargs(kwargs, input);
		if (text)
		{
			char *kwtext = text;
			text = LOCAL_COPY(kwtext);
			new_free(&kwtext);
		}
	}
	else
	{
		GET_INT_ARG(number, input);
		text = input;
	}

	if (number <= 0)
		RETURN_EMPTY;
	RETURN_IF_EMPTY(text);


	/* * */
	int		code_point,	/* The current CP we're working on */
			total,		/* How many CPs are in input */
			ignores;	/* Leading CPs to ignore */
	char *		s;		/* Pointer at next CP */
	ptrdiff_t	offset;

	total = quick_code_point_count(text);

	/* Return the whole string if it's "short" */
	if (number >= total)
		RETURN_STR(text);

	/* Skip the first 'ignores' CPs */
	ignores = total - number;
	s = text;
	while ((code_point = next_code_point2(s, &offset, 0)))
	{
		/* Invalid CPs count as 1, + we skip them. */
		if (code_point == -1)
			s++;
		else
			s += offset;

		if (--ignores <= 0)
			break;
	}

	RETURN_STR((char *)s);
}

/* 
 * $mid(start:integer number:integer text:string) -> string
 *
 * Happy path:
 *	Return the <start> through <start>+<number>th characters in <text>.
 *	 - <Start> is numbered from 0.
 *	 - It may be useful to think of <start> as "characters to skip"
 *	If the string is too "short" it will return what it can
 *
 * Specified errors (return the empty string)
 *	- If <start>, <number> or <text> is omitted
 *	- If <start> is negative
 *	- If <number> is negative or zero.
 *	- If <text> is an empty string
 *	- If there are not <start> characters in <text>
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	- If <start> is not a number the result is unspecified
 *	- If <number> Is not a number the result is unspecified
 *	- If <text> is not a well formed utf8 string, how things get counted is unspecified.
 *
 * Sharp edges/quirks/implementation details:
 *	None at this time
 *
 * Example:
 * 	$mid(2 6 the quick brown frog) returns "e quic"
 */
BUILT_IN_FUNCTION(function_mid, input)
{
	/* * */
	intmax_t	start,		/* Which CP to start at */
			number;		/* The number of CPs to retain */
	char *		text = NULL;	/* The string to work on */

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "start", KWARG_TYPE_INTEGER, &start, 1 },
			{ "number", KWARG_TYPE_INTEGER, &number, 1 },
			{ "text", KWARG_TYPE_STRING, &text, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		start = -1;
		number = -1;
		text = NULL;
		parse_kwargs(kwargs, input);
		if (text)
		{
			char *kwtext = text;
			text = LOCAL_COPY(kwtext);
			new_free(&kwtext);
		}
	}
	else
	{
		GET_INT_ARG(start, input);
		GET_INT_ARG(number, input);
		text = input;
	}

	if (start < 0)
		RETURN_EMPTY;
	if (number <= 0)
		RETURN_EMPTY;
	if (text == NULL)
		RETURN_EMPTY;
	RETURN_IF_EMPTY(text);


	/* * */
	int		count;
	int		code_point;	/* The current CP we're working on */
	char 		*s;		/* Pointer at next CP */
	char		*retval;
	ptrdiff_t	offset;

	/* Optimization - fail if the string is too short */
	if (start > quick_code_point_count(text))
		RETURN_EMPTY;

	/* Count off the initial 'start' CPs */
	for (s = text, count = 0; count < start; count++)
	{
		/* Invalid CPs count as 1, and we skip them. */
		code_point = next_code_point2(s, &offset, 0);
		if (code_point == -1)
			s++;
		else
			s += offset;
	}

	/* This is where the return value begins */
	retval = (char *)s;

	/* Optimization - return what we have if it's shorter than what was requested */
	if (number >= quick_code_point_count(retval))
		RETURN_STR(retval);

	/* Otherwise, find the end of the return value by counting off 'number' CPs */
	count = 0;
	s = retval;
	while ((code_point = next_code_point2(s, &offset, 0)))
	{
		/* Invalid CPs count as 1, + we skip them. */
		if (code_point == -1)
			s++;
		else
			s += offset;

		if (++count >= number)
			break;
	}

	/* Terminate the return value here */
	*s = 0;
	RETURN_STR(retval);
}


/* 
 * $rand(max:integer) -> integer
 *
 * Happy path:
 *	Returns a random number between 0 (inclusive) and <max> (exclusive)
 *	If <max> is 0, there is no ceiling on the number
 *
 * Specified errors (return the empty string)
 *	- If <max> is omitted or is negative
 *
 * Sharp edges/quirks/implementation details:
 *	If <max> is not a number the result is unspecified
 *
 * Example:
 *	$rand(10) will return a number >= 0 and < 10
 */
BUILT_IN_FUNCTION(function_rand, input)
{
	/* * */
	intmax_t	max_;

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "max", KWARG_TYPE_INTEGER, &max_, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		max_ = -1;
		parse_kwargs(kwargs, input);
	}
	else
	{
		GET_INT_ARG(max_, input);
	}

	if (max_ < 0)
		RETURN_EMPTY;

	/* * */
	uint64_t	randomval;

	randomval = random_number(0);
	if (max_ != 0)
		randomval %= max_;
	RETURN_INT(randomval);
}

/* 
 * $srand() -> string
 *
 * Happy path:
 *	- There is no happy path
 *
 * Specified errors (return the empty string)
 *	Using this function is an error.
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If you call this function the result is unspecified
 *
 * Sharp edges/quirks/implementation details:
 *	- This used to seed the random number generator, back when such 
 *	  things needed to be done.  I wonder if some day we may have 
 *	  to start doing that again...
 *
 * Example:
 *	$srand() will return the empty string
 */
BUILT_IN_FUNCTION(function_srand, word)
{
	RETURN_EMPTY;
}

/* 
 * $time() -> integer
 *
 * Happy path:
 *	- This returns the number of seconds since the epoch
 *	  The epoch was 1970-01-01 00:00:00 UTC
 *
 * Specified errors (return the empty string)
 *	None at this time
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	Passing any argument results in unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- Watch out for the Y2038 problem on old systems!
 *	  https://en.wikipedia.org/wiki/Year_2038_problem
 *	  64 bit time_t was ubiquitous in Issue 7 implementations,
 *	  but Issue 8 requires 64 bit time_t.
 *
 * Example:
 *	$time() returned 1777826552 when i wrote this.
 */
BUILT_IN_FUNCTION(function_time, input)
{
	RETURN_INT(time(NULL));
}

/* 
 * $stime(time:integer) -> string
 *
 * Happy path:
 *	- Convert <time>, to human readable format
 *	- Normally you do $stime($time())
 *
 * Specified errors (returns the empty string)
 *	- <time> is omitted
 *	- <time> is the literal value -1
 *
 * Specified errors (returns "<time> <invalid>"
 *	- If <time> overflows your system's (time_t)
 *	- If <time> overflows your system's (struct tm)
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	None at this time
 *
 * Sharp edges/quirks/implementation details:
 *	When (time_t) was 32 bits, you could convert every value
 *	into a (struct tm) with ctime() which was never defined
 *	to return a NULL since there were no failure conditions.
 *
 *	When (time_t) switched to 64 bits, they didn't change
 *	(struct tm) so it was possible for ctime() to fail, and
 *	it wasn't specified how it should fail.  Some systems
 *	returned an error string, others returned NULL.  
 *
 * 	Because the default behavior of CTCP UTC was to pass the
 *	attacker-provided argument to ctime() which led to NULL
 *	derefs on systems where ctime() returned NULL.
 *	https://security-tracker.debian.org/tracker/CVE-2021-29376
 *	Siimlarly, passing attacker-provided information to this 
 *	function could have led to a NULL deref.
 *
 *	As it happened, Issue 5 introduced localtime_r() which
 *	has defined behavior for every (time_t)  [it returns NULL
 *	on (struct tm) overflow.
 *
 *	We no longer use ctime(), instead there is the my_ctime()
 *	function which wraps localtime_r() and handles NULL.
 *
 * Example:
 *       $stime($time()) is the human readable form for "now"
 */
BUILT_IN_FUNCTION(function_stime, input)
{
	intmax_t	time_;

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "time", KWARG_TYPE_INTEGER, &time_, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		time_ = -1;
		parse_kwargs(kwargs, input);
	}
	else
	{
		GET_INT_ARG(time_, input);
	}

	if (time_ == -1)
		RETURN_EMPTY;

	/* * */
	const char *	retval;

	retval = my_ctime(time_);
	RETURN_STR(retval);		/* Dont put function call in macro! */
}

/* 
 * $tdiff(seconds:number) -> string
 *
 * Happy path:
 *	- Converts <seconds>, the difference between two timestamps, 
 *	  into a human readable format ("1 day 6 hours 12 minutes 42 seconds")
 *	- <seconds> may be a floating point number
 *
 * Specified errors (returns the empty string)
 *	- <seconds> is omitted
 *	- <seconds> is not a number
 *	- The integer part of <seconds> does not fit in (time_t)
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <seconds> is negative the result is unspecified
 *
 * Sharp edges/quirks/implementation details:
 *	This uses the english rules for plurals, which is probably bogus.
 *
 * Example:
 *	$tdiff(3663) would return "1 hour 1 minute 3 seconds"
 */
BUILT_IN_FUNCTION(function_tdiff, input)
{
	long double	seconds_;

	/* * */
	/* Parse the argument into 'seconds_' */
	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "seconds", KWARG_TYPE_NUMBER, &seconds_, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		seconds_ = NAN;
		parse_kwargs(kwargs, input);
	}
	else
	{
		GET_FLOAT_ARG(seconds_, input);
	}

	/* * */
	/* Convert 'seconds_' into 't' */
	long double	subsecond,
			wholesecond;
	intmax_t	i = 0;
	time_t		t;

	/*
	 * If seconds_ is NAN, then both wholesecond and subsecond should be NAN 
	 * which will result in ld_to_intmax() returning false (error)
	 */
	subsecond = modfl(seconds_, &wholesecond);
	if (!ld_to_intmax(wholesecond, &i))
		RETURN_EMPTY;

	if (!is_valid_time_t(i))
		RETURN_EMPTY;

	t = (time_t) i;

	/* * */
	/* Convert 't' into days, hours, minutes, and seconds */
	int		days, 
			hours, 
			mins, 
			secs;

	secs = t % 60;
	t /= 60;
	mins = t % 60;
	t /= 60;
	hours = t % 24;
	days = (t - hours) / 24;

	/* * * */
	/*
	 * The return value of this function is the catenation of:
	 * 	<daypart> is "1 day " | "%d days " | ""
	 * 	<hourpart> is "1 hour " | "%d hours " | ""
	 * 	<minutepart> is "1 minute " | "%d minute " | ""
	 * 	<secondpart> is "1 second" | "%d seconds" | "%d.%Lf seconds" | ""
	 * If the final character is a space, then it will be truncated
	 */
	char 	*daypart,
		*hourpart,
		*minutepart,
		*secondpart;

	daypart = NULL;
	if (days == 0)
		malloc_strcpy(&daypart, empty_string);
	else if (days == 1)
		malloc_sprintf(&daypart, "%d day ", days);
	else
		malloc_sprintf(&daypart, "%d days ", days);

	hourpart = NULL;
	if (hours == 0)
		malloc_strcpy(&hourpart, empty_string);
	else if (hours == 1)
		malloc_sprintf(&hourpart, "%d hour ", hours);
	else
		malloc_sprintf(&hourpart, "%d hours ", hours);

	minutepart = NULL;
	if (mins == 0)
		malloc_strcpy(&minutepart, empty_string);
	else if (mins == 1)
		malloc_sprintf(&minutepart, "%d minute ", mins);
	else
		malloc_sprintf(&minutepart, "%d minutes ", mins);

	secondpart = NULL;
	if (secs == 0)
	{
		if (subsecond == 0.0)
			malloc_strcpy(&secondpart, empty_string);
		else
		{
			subsecond += secs;
			malloc_sprintf(&secondpart, "%Lg seconds", subsecond);
		}
	}
	else if (secs == 1)
	{
		if (subsecond == 0.0)
			malloc_sprintf(&secondpart, "%d second", secs);
		else
		{
			subsecond += secs;
			malloc_sprintf(&secondpart, "%Lg seconds", subsecond);
		}
	}
	else
	{
		if (subsecond == 0.0)
			malloc_sprintf(&secondpart, "%d seconds", secs);
		else
		{
			subsecond += secs;
			malloc_sprintf(&secondpart, "%Lg seconds", subsecond);
		}
	}

	/* * * */
	char *		retval = NULL;

	malloc_sprintf(&retval, "%s%s%s%s",
			daypart,
			hourpart,
			minutepart,
			secondpart);

	if (retval && strlen(retval) > 0)
	{
		if (retval[strlen(retval) - 1] == ' ')
			retval[strlen(retval) - 1] = 0;
	}

	new_free(&daypart);
	new_free(&hourpart);
	new_free(&minutepart);
	new_free(&secondpart);

	RETURN_MSTR(retval);
}

/*
 * Usage: $index(characters text)
 * Returns: The number of leading characters in <text> that do not occur 
 *          anywhere in the <characters> argument.
 * Example: $index(f three fine frogs) returns 6 (the 'f' in 'fine')
 *          $index(frg three fine frogs) returns 2 (the 'r' in 'three')
 */
BUILT_IN_FUNCTION(function_index, input)
{
	char *		schars;
	size_t		cpoffset;

	GET_DWORD_ARG(schars, input);
	cpoffset = SIZE_MAX;
	cpindex(input, schars, 1, &cpoffset);
	if (cpoffset == SIZE_MAX)
		RETURN_INT(-1);
	else
		RETURN_INT(cpoffset);
}

/*
 * Usage: $rindex(characters text)
 * Returns: The number of leading characters in <text> that occur before the
 *          *last* occurance of any of the characters in the <characters> 
 *          argument.
 * Example: $rindex(f three fine frogs) returns 12 (the 'f' in 'frogs')
 *          $rindex(frg three fine frogs) returns 15 (the 'g' in 'frogs')
 */
BUILT_IN_FUNCTION(function_rindex, word)
{
	char *		chars;
	size_t		cpoffset;

	/* need to find out why ^x doesnt work */
	GET_DWORD_ARG(chars, word);
	if (!*word || !*chars)
		RETURN_INT(-1);

	cpoffset = SIZE_MAX;
	rcpindex(word + strlen(word), word, chars, 1, &cpoffset);
	if (cpoffset == SIZE_MAX)
		RETURN_INT(-1);
	else
		RETURN_INT(cpoffset);
}

/*
 * Usage: $match(pattern list of words)
 * Returns: if no words in the list match the pattern, it returns 0.
 *	    Otherwise, it returns the number of the word that most
 *	    exactly matches the pattern (first word is numbered one)
 * Example: $match(f*bar foofum barfoo foobar) returns 3
 *	    $match(g*ant foofum barfoo foobar) returns 0
 *
 * Note: it is possible to embed spaces inside of a word or pattern simply
 *       by including the entire word or pattern in quotation marks. (")
 */
BUILT_IN_FUNCTION(function_match, input)
{
	char		*pattern, 	
			*word;
	long		current_match,	
			best_match = 0,	
			match = 0, 
			match_index = 0;

	GET_FUNC_ARG(pattern, input);

	while ((word = next_func_arg(input, &input)))
	{
		match_index++;
		if ((current_match = wild_match(pattern, word)) > best_match)
		{
			match = match_index;
			best_match = current_match;
		}
	}

	RETURN_INT(match);
}

/*
 * Usage: $rmatch(word list of patterns)
 * Returns: if no pattern in the list matches the word, it returns 0.
 *	    Otherwise, it returns the number of the pattern that most
 *	    exactly matches the word (first word is numbered one)
 * Example: $rmatch(foobar f*bar foo*ar g*ant) returns 2 
 *	    $rmatch(booya f*bar foo*ar g*ant) returns 0
 * 
 * This function accepts dwords (double quoted words), so you can surround
 * patterns with double quotes if they contain spaces
 */
BUILT_IN_FUNCTION(function_rmatch, input)
{
	char		*pattern,	
			*word;
	int		current_match,	
			best_match = 0,	
			match = 0, 
			rmatch_index = 0;

	GET_FUNC_ARG(word, input);

	while ((pattern = next_func_arg(input, &input)))
	{
		rmatch_index++;
		if ((current_match = wild_match(pattern, word)) > best_match)
		{
			match = rmatch_index;
			best_match = current_match;
		}
	}

	RETURN_INT(match);
}

/*
 * Usage: 	$userhost() 		Return userhost of last sender
 *		$userhost(nick)		Return userhost of a person
 *
 * Returns: the userhost (if any) of the most previously recieved message.
 * 
 * Notes:
 *	Userhosts are part of most rfc1459 message, but in the very 
 *	beginning they weren't.  Things like /on public were established
 *	as just nicknames, because that's all they had.
 *
 * 	When Userhosts were introduced, there needed to be a way to 
 *	pass this RFC1459 information in a side channel.
 *	You'll notice we did similiar things with $tags().
 */
BUILT_IN_FUNCTION(function_userhost, input)
{
static const char unknown_userhost[] = "<UNKNOWN>@<UNKNOWN>";

	if (!*input)
		RETURN_STR(FromUserHost);

	char *		nick;
	const char *	uh;
	char *		retval = NULL;

	do
	{
		GET_FUNC_ARG(nick, input);

		if (!(uh = fetch_userhost(from_server, NULL, nick)))
			uh = unknown_userhost;
		malloc_strcat_word(&retval, space, uh, DWORD_NO);
	}
	while (input && *input);

	RETURN_MSTR(retval);
}

/* 
 * $strip(characters:dword text:string) -> string
 *
 * Happy path:
 *	This returns <text> removing every character that is present in <characters>
 *	<Characters> is always unconditionally a dword -- use " " to remove spaces
 *
 * Specified errors (return the empty string)
 *	- If <characters> or <text> is missing.
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <characters> or <text> are not utf8 strings the behavior is unspecified
 *
 * Sharp edges/quirks/implementation details:
 *	None at this time.
 *
 * Example:
 * 	$strip(f free fine frogs) returns "ree ine rogs"
 * 	$strip(" " free fine frogs) returns "freefinefrogs"
 */
BUILT_IN_FUNCTION(function_strip, input)
{
	char 		*search,
			*s, 
			*p,
			*result, 
			*r;
	int		c, 
			d,
			found;
	ptrdiff_t	offset;

	GET_DWORD_ARG(search, input);
	RETURN_IF_EMPTY(input);

	r = result = (char *)new_malloc(strlen(input) + 1);

	p = input;
	while ((c = next_code_point2(p, &offset, 1)))
	{
		ptrdiff_t	offset2;

		found = 0;
		s = search;
		while ((d = next_code_point2(s, &offset2, 1)))
		{
			if (c == d)
			{
				found = 1;
				break;
			}
			s += offset2;
		}
		if (!found)
		{
			char *	utf8str;
			char *	x;

			utf8str = alloca(16);
			ucs_to_utf8(c, utf8str, 16);
			for (x = utf8str; *x; x++)
				*r++ = *x;
		}
		p += offset;
	}
	*r = 0;
	return result;		/* DONT USE RETURN_STR HERE! */
}

/* 
 * $ischanel(channel:string) -> integer
 *
 * Happy path:
 *	Returns 1 if <channel> is a valid channel name on the current server
 *
 * Specified errors (returns 0):
 *	<channel> is omitted
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	No unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	When you are connected to a server, 005 CHANTYPES controls
 *	When you are not connected to a server, +, #, &, and ! are usd.
 *	This function does not tell you whether a channel is in use.
 *
 * Example:
 *	$ischannel(#epic) returns 1
 *	$ischannel(hop) returns 0
 */
BUILT_IN_FUNCTION(function_ischannel, input)
{
	char *	channel;
	int	ret;

	GET_FUNC_ARG(channel, input);
	ret = is_channel(channel);
	RETURN_INT(ret);
}

/* 
 * $ischanop(nickname:string channel:string) -> integer
 *
 * Happy path:
 *	Returns 1 if <nickname> is a chanop on <channel>
 *
 * Specified errors 
 *	- Returns empty string - <nickname> or <channel> are missing
 *	- Returns 0 - You are not on <channel> on the current server
 *	- Returns 0 - <nickname> is not on <channel> on the current server
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	No unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- You can only tell if if someone is a chanop on channels you're on!
 *	- It only works with the current server, so if you need to check
 *	  a different server, use   /xeval -s <server> {....}
 *	- The user not being a chanop returns 0 even though this is not an error
 *
 * Example:
 * 	$ischanop(hop #epic) might return 1 ;-) 
 */
BUILT_IN_FUNCTION(function_ischanop, input)
{
	char 	*nickname_,
		*channel;
	int	retval;

	GET_FUNC_ARG(nickname_, input);
	GET_FUNC_ARG(channel, input);
	retval = is_chanop(channel, nickname_);
	RETURN_INT(retval);
}


/* 
 * $word(word_number:integer word_list:string) -> string
 *
 * Happy path:
 *	Return the <word_number>th word in <word_list>.
 *	Words count from 0 (ie, the first word is word 0)
 *	If /xdebug dword is on, then <word_list> will honor dwords.
 *	If /xdebug dword is off, then it won't.
 *	The word will be "flattened" (that is, the surrounding double quotes
 *	   will be removed and any escaped double quotes will be de-escaped
 *
 * Specified errors (return the empty string)
 *	- If <number> or <text> is missing.
 *	- If <number> is a negative number
 *	- If there are not <number> words in <word_list>
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <number> is not a number the result is unspecified
 *
 * Sharp edges/quirks/implementation details:
 *	- Even if you turn on /xdebug dword, the output will be a text string.
 *	  Some scripts do this to create a word list within a word list.
 *	- If the word you extract is zero length (""), then the return value
 *	  will be the empty string even though this is not an error.
 *
 * Example:
 * 	$word(3 one two three four five) returns "four" (think about it)
 */
BUILT_IN_FUNCTION(function_word, word)
{
	int	cvalue;
	char	*w_word;

	GET_INT_ARG(cvalue, word);
	if (cvalue < 0)
		RETURN_EMPTY;

	while (cvalue-- > 0 && word && *word)
		next_func_arg(word, &word);

	GET_FUNC_ARG(w_word, word);
	RETURN_STR(w_word);
}

/* 
 * $qword(word_number:integer word_list:string) -> dword
 *
 * Happy path:
 *	A version of $word() that will return the word surrounded by double
 *	quotes and with internal double quotes escaped if it needs to be.
 *	If /xdebug dword is on, then <word_list> will honor dwords.
 *	If /xdebug dword is off, then it won't.
 *
 * Specified errors (return the empty string)
 *	- If <number> or <text> is missing.
 *	- If <number> is a negative number
 *	- If there are not <number> words in <word_list>
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	If <number> is not a number the result is unspecified
 *
 * Sharp edges/quirks/implementation details:
 *	- That you have to turn on /xdebug dword to honor dwords is inexplicable.
 *	- If the word you extract is zero length (""), then the return value
 *	  will be the empty string even though this is not an error.
 *
 * Apologies:
 *	See, $word() will "flatten" the word (by removing double quotes and 
 *	unescaping internal double quotes) even if /xdebug dword is on. 
 *	So how do you extract a dword so you can use it as a dword?  
 *	That's what this function is for.   
 *	Why we didn't call it $dword() is beyond me.
 *
 * Example:
 *	XXX TODO XXX
 */
BUILT_IN_FUNCTION(function_qword, word)
{
	int	cvalue;
	char *	w_word;
	char *	retval = NULL;

	GET_INT_ARG(cvalue, word);
	if (cvalue < 0)
		RETURN_EMPTY;

	while (cvalue-- > 0 && word && *word)
		next_func_arg(word, &word);

	GET_FUNC_ARG(w_word, word);
	malloc_strcat_word(&retval, space, w_word, DWORD_DWORDS);
	RETURN_MSTR(retval);
}

/* 
 * $connect(anything:string) -> empty string
 *
 * Happy path:
 *	There is no happy path
 *
 * Specified errors  (returns the empty string)
 *	Use of this function is an error
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- This is a placeholder for forwards and backwards compatability.
 *
 * Example:
 *	$connect() currently returns the empty string no matter what you do
 */

BUILT_IN_FUNCTION(function_connect, input)
{
#if 0
	char *	host;
	char *	port;
	char *	v;
	int	family = AF_INET;

	GET_FUNC_ARG(host, input);
	GET_FUNC_ARG(port, input);
	if (input && *input)
	{
		GET_FUNC_ARG(v, input)

		/* Figure out what family the user wants */
		if (*v == 'v' || *v == 'V')
			v++;
		if (*v == '4')
			family = AF_INET;
		else if (*v == '6')
			family = AF_INET6;
		else if (*v == 'u' || *v == 'U')
			family = AF_UNSPEC;
	}

	return dcc_raw_connect(host, port, family);	/* DONT USE RETURN_STR HERE! */
#else
	RETURN_EMPTY;
#endif
}

/* 
 * $listen(anything:string) -> empty string
 *
 * Happy path:
 *	There is no happy path
 *
 * Specified errors  (returns the empty string)
 *	Use of this function is an error
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- This is a placeholder for forwards and backwards compatability.
 *
 * Example:
 *	$listen() currently returns the empty string no matter what you do
 */
BUILT_IN_FUNCTION(function_listen, input)
{
#if 0
	int	port = 0;
	char *	v;
	int	family = AF_INET;

	/* Oops. found by CrowMan, listen() has a default. erf. */
	if (input && *input)
	{
		char *tmp, *ptr;
		if ((tmp = next_func_arg(input, &input)))
		{
			port = strtoul(tmp, &ptr, 0);
			if (ptr == tmp)
				RETURN_EMPTY;	/* error. */
		}

		if (input && *input)
		{
			GET_FUNC_ARG(v, input)

			/* Figure out what family the user wants */
			if (*v == 'v' || *v == 'V')
				v++;
			if (*v == '4')
				family = AF_INET;
			else if (*v == '6')
				family = AF_INET6;
			else if (*v == 'u' || *v == 'U')
				family = AF_UNSPEC;
		}
	}

	return dcc_raw_listen(family, port);	/* DONT USE RETURN_STR HERE! */
#else
	RETURN_EMPTY;
#endif
}

/* 
 * $toupper(anything:string) -> string
 *
 * Happy path:
 *	It returns <anything> in uppercase
 *
 * Specified errors 
 *	There are no specified errors
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- This function is UTF8 aware and may malfunction if given binary data.
 *	- The folding is done with your system's UTF8 towupper_l()
 *
 * Example:
 *	$toupper(MaRY Had A LITTe lAMB) would return "MARY HAD A LITTLE LAMB"
 */
BUILT_IN_FUNCTION(function_toupper, input)
{
	return (upper(malloc_strdup(input)));
}

/* 
 * $tolower(anything:string) -> string
 *
 * Happy path:
 *	It returns <anything> in lowercase
 *
 * Specified errors 
 *	There are no specified errors
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- This function is UTF8 aware and may malfunction if given binary data.
 *	- The folding is done with your system's UT8 towlower_l()
 *
 * Example:
 *	$tolower(MaRY Had A LITTe lAMB) would return "mary had a little lamb"
 */
BUILT_IN_FUNCTION(function_tolower, input)
{
	return (lower(malloc_strdup(input)));
}

/* 
 * $curpos() -> integer
 *
 * Happy path:
 *	It returns the position of the cursor in the input line ($L)
 *	- The value is suitable for passing to string manip functions.
 *	- Yes, the function is utf-8 aware.
 *
 * Specified errors 
 *	- Returns -1 if the current window is not on a screen
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- There is no way to specify the target window, so you would need to
 *	  change the current window with an /xeval -w <windesc> {....}
 *
 * Example:
 *	$mid($curpos() 1 $L)  would return the character under the cursor,
 *		assuming there were no error conditions
 */
BUILT_IN_FUNCTION(function_curpos, input)
{
	RETURN_INT(cursor_position(get_window_screennum(0)));
}

/* 
 * $mychannels() -> string
 * $mychannels(<server_refnum:integer>) -> string
 * $mychannels(<window_description:string>) -> string
 * $mychannels(#<window_refnum:integer>) -> string
 *
 * Happy path:
 *	It returns all of the channels that you have on a server
 *	- With no argument it defaults to the current server
 *	- When the argument is an integer it is taken as a server refnum
 *	- When the argument is not an integer it is taken as a window description
 *	- The window description may be prefixed with a # so you can specify a window refnum
 *
 * Specified errors (return the empty string)
 *	- If the provided/effective server refnum is invalid
 *	- If the provided/effective server refnum is not registered
 *	- If the window description is invalid
 *	- If the window is not connected to a server
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *	- If the server is not open or does not have any channels, it will return 
 *	  the empty string even though this is not an error
 *
 * Example:
 *	$mychannels() will return all channels on the current server
 *	$mychannels(#0) will return all channels on the current window
 */
BUILT_IN_FUNCTION(function_channels, input)
{
	int	server_refnum;
	char *	retval;

	/*
	 * Parse server_refnum, possibly through a window refnum
	 */
	if (!*input)
		server_refnum = from_server;
	else if (isdigit(*input)) 
		GET_INT_ARG(server_refnum, input)
	else
	{
		int	window_refnum;

		if (*input == '#')
			input++;

 		if ((window_refnum = lookup_window(input)) <= 0)
			RETURN_EMPTY;

		server_refnum = get_window_server(window_refnum);
	}

	/* An unregistered server cannot have channels; we don't need to ask */
	if (!is_server_registered(server_refnum))
		RETURN_EMPTY;

	retval = create_channel_list(server_refnum);
	RETURN_MSTR(retval);
}

/* 
 * $myservers() -> string
 * $myservers(any:string) -> string
 *
 * Happy path: 
 *	Without argument: Returns a list of all server hostnames (in order from server 0)
 *	With any argument: Returns all server refnums that are currently registered
 *
 * Specified errors (return the empty string)
 *	There are no specified errors
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges/quirks/implementation details:
 *   - The argument you specify does not matter and is ignored,
 *   - It is odd that without arguments it returns hostnames (which are not useful on
 *	their own) and with any argument it returns refnums.
 *
 * Example:
 *	$myservers(x) will return all registered servers
 */
BUILT_IN_FUNCTION(function_servers, input)
{
	int	count;
	char *	retval;

	if (!input || !*input)
	{
		retval = server_list_to_string();
		RETURN_MSTR(retval);
	}

	retval = NULL;
	for (count = 0; count < server_list_size(); count++)
	{
		if (is_server_registered(count))
			malloc_strcat_word(&retval, space, ltoa(count), DWORD_NO);
	}

	RETURN_MSTR(retval);
}

/* 
 * $pid() -> integer
 *
 * Happy path: Returns our process id from getpid(2)
 *
 * Specified errors (return the empty string)
 *	There are no specified errors
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges:
 *	There are no sharp edges
 *
 * Example:
 *	$pid() will return an integer
 */
BUILT_IN_FUNCTION(function_pid, input)
{
	RETURN_INT(getpid());
}

/* 
 * $ppid() -> integer
 *
 * Happy path: Returns the parent process id from getppid(2)
 *
 * Specified errors (return the empty string)
 *	There are no specified errors
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges:
 *	There are no sharp edges
 *
 * Example:
 *	$ppid() will return an integer
 */
BUILT_IN_FUNCTION(function_ppid, input)
{
	RETURN_INT(getppid());
}


/* 
 * $strftime(seconds:unsigned strftime_format:string) -> string
 * $strftime(strftime_format:string) -> string
 *
 * Happy path: Converts a timestamp into a human-readable form using strftime().
 *	- If <seconds> is omitted, then the current time is used.
 *
 * Specified errors (return the empty string)
 *	- <seconds> is not a valid (time_t) on your system
 *	- <seconds> cannot be represented by a (struct tm) on your system
 *	- <strftime format> is missing
 *	- Your <strftime_format) rendered to more than 128 bytes
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges:
 *   - The return value is limited to 128 bytes.  If your format
 *	  results in longer than that, it will be truncated.
 *   - This is the same as $E but you might have assigned something else to $E.
 *   - You know, there should be a built in function to get inline expandos...
 *
 * Original contribution by:	hari (markc@arbld.unimelb.edu.au)
 *
 * Example:
 *	$strftime(%c) returns the "default timestamp"
 */
BUILT_IN_FUNCTION(function_strftime, input)
{
	intmax_t	seconds_;
	time_t		seconds;
	char *		strftime_format;
	char *		retval;
	struct tm	tm;

	/* Parse "seconds" */
	if (!isdigit(*input))
		seconds_ = time(NULL);
	else
		GET_INT_ARG(seconds_, input);

	/* Before casting an (intmax_t) to (time_t) we must validate it */
	if (!is_valid_time_t(seconds_))
		RETURN_EMPTY;
	seconds = (time_t)seconds_;

	/* Parse "strftime_format" */
	if (!*input)
		RETURN_EMPTY;
	strftime_format = input;

	/* Prepare for work */
	memset(&tm, 0, sizeof(tm));
	retval = new_malloc(128);
	memset(retval, 0, 128);

	/* localtime_r() will return NULL on error */
	if (!localtime_r(&seconds, &tm))
		*retval = 0;	/* Returning empty */

	/* strftime() returns 0 on error */
	else if (!strftime(retval, 128, strftime_format, &tm))
		*retval = 0;	/* Returning empty */

	return retval;
}

/* 
 * $idle()
 *
 * Happy path: Returns the number of seconds since you last pressed a key
 *
 * Specified errors (return the empty string)
 *   This funciton never fails
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *	There is no unspecified behavior
 *
 * Sharp edges:
 *   - This is the same as $E but you might have assigned something else to $E.
 *   - You know, there should be a built in function to get inline expandos...
 *
 * Example:
 *   $idle()   
 */
BUILT_IN_FUNCTION(function_idle, input)
{
	return alias_idle();
}



/* The new "added" functions */

/* 
 * $before(<number> "<chars>" string of text)
 * $before("<chars>" string of text)
 *
 * Happy path: Return the portion of "string of text" before the <number>th
 *   instance of any character in <chars>.  
 * - If not provided, the default <number> is 1.
 * - <chars> may be double quoted, useful if it contains spaces
 * - If <number> is positive, it counts from the start of string
 * - If <number> is negative, it counts from the end of string
 *
 * Specified errors (return the empty string)
 *   - <chars> or "string of text" are missing
 *   - None of the <chars> was found in "string of text"
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *   - If <number> is zero, return value is unspecified
 *
 * Sharp edges:
 *   - If the first character in "string of text" is in <chars>
 *     it will return an empty string, but this is not an error.
 *
 * Example:
 *   $before(! nick!user@host.com) returns "nick"
 */
BUILT_IN_FUNCTION(function_before, word)
{
	char *		pointer;
	char *		chars;
	char *		tmp;
	long		numint;
	ptrdiff_t	offset;
	int		found;

	GET_DWORD_ARG(tmp, word);			/* DONT DELETE TMP! */
	numint = my_atol(tmp);

	if (numint)
	{
		GET_DWORD_ARG(chars, word);
	}
	else
	{
		numint = 1;
		chars = tmp;
	}

	if (numint < 0 && strlen(word))
		pointer = word + strlen(word);
	else
		pointer = word;

	found = 0;
	offset = search_for(word, pointer, chars, numint, &found);
	if (found == 0)
		RETURN_EMPTY;

	pointer[offset] = 0;
	RETURN_STR(word);
}

/*
 * $after(<number> "<chars>" string of text)
 * $after("<chars>" string of text)
 *
 * Happy path: Return the portion of "string of text" after the <number>th
 *   instance of any character in <chars>.  
 * - If not provided, the default <number> is 1.
 * - <chars> may be double quoted, useful if it contains spaces
 * - If <number> is positive, it counts from the start of string
 * - If <number> is negative, it counts from the end of string
 *
 * Specified errors (return the empty string)
 *   - <chars> or "string of text" are missing
 *   - None of the <chars> was found in "string of text"
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *   - If <number> is zero, return value is unspecified
 *
 * Sharp edges:
 *   - If there is no text in "string of text" after <chars>,
 *     it will return an empty string, but this is not an error.
 *
 * Example:
 *   $after(! nick!user@host.com)  returns "user@host.com"
 */
BUILT_IN_FUNCTION(function_after, word)
{
	char *		chars;
	char *		pointer;
	char *		tmp;
	long		numint;
	ptrdiff_t	offset;
	int		found;
	char *		match;
	ptrdiff_t	cplen;

	GET_DWORD_ARG(tmp, word);
	numint = my_atol(tmp);

	if (numint)
	{
		GET_DWORD_ARG(chars, word)
	}
	else
	{
		numint = 1;
		chars = tmp;
	}

	/* Start at the null */
	if (numint < 0 && strlen(word))
		pointer = word + strlen(word);
	else
		pointer = word;

	found = 0;
	offset = search_for(word, pointer, chars, numint, &found);
	if (found == 0)
		RETURN_EMPTY;

	/* Skip over the whole matched code point, not just one byte */
	match = pointer + offset;
	if (next_code_point2(match, &cplen, 0) <= 0 || cplen < 1)
		cplen = 1;
	RETURN_STR(match + cplen);
}

/*
 * $leftw(<number> string of text)
 *
 * Happy path: Return the left (first) <number>th words in "string of text"
 *
 * Specified errors (return the empty string)
 *   - <number> or "string of text" are missing
 *   - <number> is negative or zero
 *
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *   $leftw(3 now is the time for) returns "now is the"
 */
BUILT_IN_FUNCTION(function_leftw, word)
{
	int value;
 
	GET_INT_ARG(value, word);
	if (value < 1)
		RETURN_EMPTY;

	return (extractfw(word, 0, value-1));	/* DONT USE RETURN_STR HERE! */
}

/*
 * $rightw(<number> string of text)
 *
 * Happy path: Return the right (final) <number>th words in "string of text"
 *
 * Specified errors (return the empty string)
 *   - <number> or "string of text" are missing
 *   - <number> is negative or zero
 *
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *   $rightw(3 now is the time for) returns "the time for"
 */
BUILT_IN_FUNCTION(function_rightw, word)
{
	int     value;

	GET_INT_ARG(value, word);
	if (value < 1)
		RETURN_EMPTY;
		
	return extractfw2(word, -value, EOS); 
}


/*
 * $midw(<start> <number> string of text)
 *
 * Happy path: Return <number> words starting at word <start> in "string of text"
 * <start> counts from 0 (the first word is word 0)
 *
 * Specified errors (return the empty string)
 *   - <start> or <number> or "string of text" are missing
 *   - <start> or <number> are not integers
 *   - <number> is negative or zero
 *
 * Unspecified behavior (doctor, it hurts when i do this)
 *   - If <start> is negative, return value is unspecified
 *
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *   $midw(2 2 now is the time for) returns "the time"
 */
BUILT_IN_FUNCTION(function_midw, word)
{
	int     start, num;

	GET_INT_ARG(start, word);
	GET_INT_ARG(num, word);

	if (num < 1)
		RETURN_EMPTY;

	return extractfw(word, start, (start + num - 1));
}

/*
 * $notw(<number> string of text)
 *
 * Happy path:  Return "string of text" with the <number>th word removed.
 *  <number> counts from 0 (the first word is word 0)
 *  If <number> is negative, it returns "string of text" unmodified
 *
 * Specified errors (return the empty string)
 *  - <number> or "string of text" is missing
 *  - <number> is not an integer
 *
 * Unspecified behavior
 *	There is no unspecified behavior
 * 
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *   $notw(3 now is the time for) returns "now is the for"
 */
BUILT_IN_FUNCTION(function_notw, word)
{
	int     where;
	char *	retval;
	
	GET_INT_ARG(where, word);

	/* An invalid word simply returns the string as-is */
	if (where < 0)
		RETURN_STR(word);

	if (where > 0)
	{
		char 	*part1, 
			*part2;

		part1 = extractfw(word, 0, (where - 1));
		part2 = extractfw(word, (where + 1), EOS);
		retval = malloc_strdup(part1);
		/* if part2 is there, append it. */
		malloc_strcat_wordlist(&retval, space, part2);
		new_free(&part1);
		new_free(&part2);
	}
	else /* where == 0 */
		retval = extractfw(word, 1, EOS);

	return retval;				/* DONT USE RETURN_STR HERE! */
}

/*
 * $restw(<number> string of text)
 *
 * Happy path:  Return "string of text" starting with and including the <number>th word
 *  <number> counts from 0 (the first word is word 0)
 *
 * Specified errors (return the empty string)
 *  - <number> or "string of text" is missing
 *  - <number> is not an integer
 *  - <number> is negative
 *
 * Unspecified behavior
 *	None at this time
 * 
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *   $restw(3 now is the time for) returns "time for"
 */
BUILT_IN_FUNCTION(function_restw, word)
{
	int     where;
	
	GET_INT_ARG(where, word);
	if (where < 0)
		RETURN_EMPTY;
	return extractfw(word, where, EOS);
}

/*
 * $remw(<word> string of text)
 *
 * Happy path:  Return "string of text" with the word "word" removed
 *  <word> is converted to a number with $findw(<word> string of text)
 *  Then $notw(<number> string of text)
 *  <word> does not have to be present in "string of text"
 *
 * Specified errors (return the empty string)
 *	None at this time, which seems odd
 *
 * Unspecified behavior
 *	None at this time
 * 
 * Sharp edges:
 *   - Only the first (left-most) instance of <word> is removed.
 *   - Leading and trailing whitespace in wordlists is always subject to trimming
 *
 * Example:
 *    $remw(the now is the time for) returns "now is time for"
 */
BUILT_IN_FUNCTION(function_remw, word)
{
	int	where;
	char *	word_;
	char *	placeholder;
	char *	retval;

	word_ = LOCAL_COPY(word);
	where = my_atol((placeholder = function_findw(word_)));
	new_free(&placeholder);

	/* Whack off the word we're looking for... */
	GET_FUNC_ARG(word_, word);
	(void)word_;

	/* XXX Cut and pasted from $notw(). */
        /* An invalid word simply returns the string as-is */
        if (where < 0)
                RETURN_STR(word);

        if (where > 0)
        {
                char *part1, *part2;
                part1 = extractfw(word, 0, (where - 1));
                part2 = extractfw(word, (where + 1), EOS);
                retval = malloc_strdup(part1);
                /* if part2 is there, append it. */
                malloc_strcat_wordlist(&retval, space, part2);
                new_free(&part1);
                new_free(&part2);
        }
        else /* where == 0 */
                retval = extractfw(word, 1, EOS);

	return retval;			/* DON'T USE RETURN_STR HERE */
}

/*
 * $insertw(<number> <word> string of text)
 *
 * Happy path:  Return "string of text" such that <word> is the <number>th word
 *  <number> is counted from 0.  
 *  If <number> is negative, then it will be treated as if it were 0.
 *
 * Specified errors (return the empty string)
 *	<number>, <word> or "string of text" is missing
 *
 * Unspecified behavior
 *	None at this time
 * 
 * Sharp edges:
 *   - Leading and trailing whitespace in wordlists is always unspecified
 *
 * Example:
 *    $insertw(3 foo now is the time for) returns "now is the foo time for"
 */
BUILT_IN_FUNCTION(function_insertw, word)
{
	int     where;
	char *	what;
	char 	*str1, 
		*str2;
	char *	retval;

	GET_INT_ARG(where, word);
	
	retval = NULL;

	/* If the word goes at the front of the string, then it
	   already is: return it. ;-) */
	if (where < 1)
		retval = malloc_strdup(word);
	else
	{
		GET_FUNC_ARG(what, word);
		str1 = extractfw(word, 0, (where - 1));
		str2 = extractfw(word, where, EOS);

		malloc_strcat_wordlist(&retval, space, str1);
		malloc_strcat_word(&retval, space, what, DWORD_DWORDS);
		malloc_strcat_wordlist(&retval, space, str2);

		new_free(&str1);
		new_free(&str2);
	}

	return retval;				/* DONT USE RETURN_STR HERE! */
}

/* $chngw(num word string of text)
 * returns "string of text" such that the "num"th word is removed 
 * and replaced by "word"
 * NOTE: the first word is numbered 0
 * EX: $chngw(3 foo now is the time for) returns "now is the foo for"
 */
BUILT_IN_FUNCTION(function_chngw, word)
{
	int     which;
	char    *what;
	char	*str1, 
		*str2;
	
	GET_INT_ARG(which, word);
	GET_FUNC_ARG(what, word);

	if (which < 0)
		RETURN_STR(word);

	/* hmmm. if which is 0, extract does the wrong thing. */
	str1 = extractfw(word, 0, which - 1);
	str2 = extractfw(word, which + 1, EOS);

	malloc_strcat_word(&str1, space, what, DWORD_DWORDS);
	malloc_strcat_wordlist(&str1, space, str2);
	new_free(&str2);
	return str1;
}


/* $common (string of text / string of text)
 * Given two sets of words seperated by a forward-slash '/', returns
 * all words that are found in both sets.
 * EX: $common(one two three / buckle my two shoe one) returns "one two"
 * NOTE: returned in order found in first string.
 * NOTE: This may fudge if you have a word in the first set for which
 *       there is a word in the second set that is a superset of the word:
 *	 $common(one two three / phone ooga booga) returns "one"
 */
BUILT_IN_FUNCTION(function_common, word)
{
	char *	left = (char *) 0;
	char *	right = (char *) 0;
	char **	leftw = NULL;
	char **	rightw = NULL;
	int	leftc, 
		lefti,
		rightc, 
		righti;
	char *	retval = NULL;

	left = word;
	if (!(right = strchr(word,'/')))
		RETURN_EMPTY;

	*right++ = 0;
	leftc = split_wordlist(left, &leftw, DWORD_DWORDS);
	rightc = split_wordlist(right, &rightw, DWORD_DWORDS);

	for (lefti = 0; lefti < leftc; lefti++)
	{
		for (righti = 0; righti < rightc; righti++)
		{
			if (rightw[righti] && !my_stricmp(leftw[lefti], rightw[righti]))
			{
				malloc_strcat_word(&retval, space, leftw[lefti], DWORD_DWORDS);
				rightw[righti] = NULL;
			}
		}
	}

	new_free((char **)&leftw);
	new_free((char **)&rightw);

	RETURN_MSTR(retval);
}

/* 
 * $diff(string of text / string of text)
 * given two sets of words, seperated by a forward-slash '/', returns
 * all words that are not found in both sets
 * EX: $diff(one two three / buckle my two shoe)
 * returns "one three buckle my shoe"
 */
BUILT_IN_FUNCTION(function_diff, word)
{
	char 	*left = NULL,
	     	*right = NULL, 
		*retval = NULL;
	char 	**rightw = NULL,
		 **leftw = NULL;
	int 	lefti, 
		leftc,
	    	righti, 
		rightc;
	int 	found;

	left = word;
	if ((right = strchr(word, '/')) == (char *) 0)
		RETURN_EMPTY;

	*right++ = 0;
	leftc = split_wordlist(left, &leftw, DWORD_DWORDS);
	rightc = split_wordlist(right, &rightw, DWORD_DWORDS);

	for (lefti = 0; lefti < leftc; lefti++)
	{
		found = 0;
		for (righti = 0; righti < rightc; righti++)
		{
			if (rightw[righti] && !my_stricmp(leftw[lefti], rightw[righti]))
			{
				found = 1;
				rightw[righti] = NULL;
			}
		}
		if (!found)
			malloc_strcat_word(&retval, space, leftw[lefti], DWORD_DWORDS);
	}

	for (righti = 0; righti < rightc; righti++)
	{
		if (rightw[righti])
			malloc_strcat_word(&retval, space, rightw[righti], DWORD_DWORDS);
	}

	new_free((char **)&leftw);
	new_free((char **)&rightw);

	RETURN_MSTR(retval);
}

char *wrapper_pattern(char *word, int mode)
{
	char    *blah;
	char    *retval = NULL;
	char    *pattern;

	GET_FUNC_ARG(pattern, word)
	while (((blah = next_func_arg(word, &word)) != NULL))
	{
		if (!!wild_match(pattern, blah) == !!mode)
			malloc_strcat_word(&retval, space, blah, DWORD_DWORDS);
	}
	RETURN_MSTR(retval);
}

/* $pattern(pattern string of words)
 * given a pattern and a string of words, returns all words that
 * are matched by the pattern
 * EX: $pattern(f* one two three four five) returns "four five"
 */

BUILT_IN_FUNCTION(function_pattern, word) {
	return(wrapper_pattern(word, 1));
}

/* $filter(pattern string of words)
 * given a pattern and a string of words, returns all words that are 
 * NOT matched by the pattern
 * $filter(f* one two three four five) returns "one two three"
 */

BUILT_IN_FUNCTION(function_filter, word) {
	return(wrapper_pattern(word, 0));
}

char *	wrapper_rpattern (char *word, int mode)
{
	char    *blah;
	char    *retval = NULL;
	char    *pattern;

	GET_FUNC_ARG(blah, word)

	while ((pattern = next_func_arg(word, &word)) != NULL)
	{
		if (!!wild_match(pattern, blah) == !!mode)
			malloc_strcat_word(&retval, space, pattern, DWORD_DWORDS);
	}
	RETURN_MSTR(retval);
}

/* $rpattern(word list of patterns)
 * Given a word and a list of patterns, return all patterns that
 * match the word.
 * EX: $rpattern(user@host.com *@* user@* f*@*.com)
 * returns "*@* user@*"
 */

BUILT_IN_FUNCTION(function_rpattern, word) {
	return(wrapper_rpattern(word, 1));
}

/* $rfilter(word list of patterns)
 * given a word and a list of patterns, return all patterns that
 * do NOT match the word
 * EX: $rfilter(user@host.com *@* user@* f*@*.com)
 * returns "f*@*.com"
 */

BUILT_IN_FUNCTION(function_rfilter, word) {
	return(wrapper_rpattern(word, 0));
}

/* $copattern(pattern var_1 var_2)
 * Given a pattern and two variable names, it returns all words
 * in the variable_2 corresponding to any words in variable_1 that
 * are matched by the pattern
 * EX: @nicks = [nick1 nick2 nick3]
 *     @userh = [user1@host1.com user2@host1.com user3@host2.com]
 *     $copattern(*@host1.com userh nicks) 
 *	returns "nick1 nick2"
 */
#define COPATFUNC(fn, pat, arg, sense)                                 \
BUILT_IN_FUNCTION((fn), word)                                          \
{                                                                      \
       char    *retval = (char *) 0,                                    \
	       *pattern = (char *) 0,                                  \
               *firstl = (char *) 0, *firstlist = (char *) 0, *firstel = (char *) 0,       \
               *secondl = (char *) 0, *secondlist = (char *) 0, *secondel = (char *) 0;    \
       char    *sfirstl, *ssecondl;                                          \
                                                                             \
       GET_DWORD_ARG(pattern, word);                                         \
       GET_FUNC_ARG(firstlist, word);                                       \
       GET_FUNC_ARG(secondlist, word);                                      \
                                                                             \
       firstl = get_variable(firstlist);                                     \
       secondl = get_variable(secondlist);                                   \
       sfirstl = firstl;                                                     \
       ssecondl = secondl;                                                   \
                                                                             \
       while ((firstel = next_func_arg(firstl, &firstl)))                     \
       {                                                                     \
               if (!(secondel = next_func_arg(secondl, &secondl)))            \
                       break;                                                \
                                                                             \
               if ((sense) == !wild_match((pat), (arg)))                     \
                       malloc_strcat_word(&retval, space, secondel, DWORD_DWORDS); \
       }                                                                     \
       new_free(&sfirstl);                                                   \
       new_free(&ssecondl);                                                  \
       RETURN_MSTR(retval);                                                   \
}
COPATFUNC(function_copattern, pattern, firstel, 0)
COPATFUNC(function_corpattern, firstel, pattern, 0)
COPATFUNC(function_cofilter, pattern, firstel, 1)
COPATFUNC(function_corfilter, firstel, pattern, 1)
#undef COPATFUNC


/* $beforew(pattern string of words)
 * returns the portion of "string of words" that occurs before the 
 * first word that is matched by "pattern"
 * EX: $beforew(three one two three o leary) returns "one two"
 */
BUILT_IN_FUNCTION(function_beforew, word)
{
	int     where;
	char	*word_ = (char *) 0;
	char	*placeholder;

	word_ = LOCAL_COPY(word);
	where = my_atol((placeholder = function_findw(word))) + 1;
	new_free(&placeholder);

	if (where < 1)
		RETURN_EMPTY;

	placeholder = extractfw(word_, 1, where - 1);
	return placeholder;
}
		
/* Same as above, but includes the word being matched */
BUILT_IN_FUNCTION(function_tow, word)
{
	int     where;
	char	*word_ = (char *) 0;
	char	*placeholder;

	word_ = LOCAL_COPY(word);
	where = my_atol((placeholder = function_findw(word))) + 1;
	new_free(&placeholder);

	if (where < 1)
		RETURN_EMPTY;

	placeholder = extractfw(word_, 1, where);
	return placeholder;
}

/* Returns the string after the word being matched */
BUILT_IN_FUNCTION(function_afterw, word)
{
	int     where;
	char	*word_ = (char *) 0;
	char	*placeholder;

	word_ = malloc_strdup(word);
	placeholder = function_findw(word);
	where = my_atol(placeholder) + 1;

	new_free(&placeholder);

	if (where < 1)
	{
		new_free(&word_);
		RETURN_EMPTY;
	}
	placeholder = extractfw(word_, where + 1, EOS);
	new_free(&word_);
	return placeholder;
}

/* Returns the string starting with the word being matched */
BUILT_IN_FUNCTION(function_fromw, word)
{
	int     where;
	char 	*word_ = (char *) 0;
	char	*placeholder;

	word_ = malloc_strdup(word);
	placeholder = function_findw(word);
	where = my_atol(placeholder) + 1;

	new_free(&placeholder);

	if (where < 1)
	{
		new_free(&word_);
		RETURN_EMPTY;
	}

	placeholder = extractfw(word_, where, EOS);
	new_free(&word_);
	return placeholder;
}

/* Cut and paste a string */
BUILT_IN_FUNCTION(function_splice, word)
{
	char    *variable;
	int	start;
	int	length;
	char 	*left_part = NULL;
	char	*middle_part = NULL;
	char	*right_part = NULL;
	char	*old_value = NULL;
	char	*new_value = NULL;
	int	num_words;

	GET_FUNC_ARG(variable, word);
	GET_INT_ARG(start, word);
	GET_INT_ARG(length, word);

	old_value = get_variable(variable);
	num_words = count_words(old_value, DWORD_DWORDS, "\"");

	if (start < 0)
	{
		if ((length += start) <= 0)
			RETURN_EMPTY;
		start = 0;
	}

	if (start >= num_words)
	{
		left_part = malloc_strdup(old_value);
		middle_part = malloc_strdup(empty_string);
		right_part = malloc_strdup(empty_string);
	}

	else if (start + length >= num_words)
	{
		left_part = extractfw(old_value, 0, start - 1);
		middle_part = extractfw(old_value, start, EOS);
		right_part = malloc_strdup(empty_string);
	}

	else
	{
		left_part = extractfw(old_value, 0, start - 1);
		middle_part = extractfw(old_value, start, start + length - 1);
		right_part = extractfw(old_value, start + length, EOS);
	}

	malloc_strcat_wordlist(&new_value, space, left_part);
	malloc_strcat_wordlist(&new_value, space, word);
	malloc_strcat_wordlist(&new_value, space, right_part);

	add_var_alias(variable, new_value, 0);

	new_free(&old_value);
	new_free(&new_value);
	new_free(&left_part);
	new_free(&right_part);
	return middle_part;
}

/* Worked over by jfn on 3/20/97.  If it breaks, yell at me. */
BUILT_IN_FUNCTION(function_numonchannel, word)
{
	RETURN_INT(number_on_channel(next_func_arg(word, &word), from_server));
}
	
/* Worked over by jfn on 3/20/97.  If it breaks, yet all me. */
/*
 * ircII2.8.2 defines $onchannel as:
 *   $onchannel(nick channel)
 * Which returns 1 if nick is on channel, 0, if not.
 * It returns empty on some kind of bizarre error.
 *
 * We had previously defined $onchannel as:
 *   $onchannel(channel)
 * Which returned everyone on the given channel
 * Which is a synonym for ircII2.8.2's $chanusers().
 */
BUILT_IN_FUNCTION(function_onchannel, word)
{
	char		*channel;
	char		*nicks = NULL;

	channel = next_func_arg(word, &word);
	if ((nicks = create_nick_list(channel, from_server)))
		return nicks;
	else
	{
		if (!nicks && (!word || !*word))
			RETURN_EMPTY;

		nicks = channel;
		channel = next_func_arg(word, &word);
		RETURN_INT(is_on_channel(channel, nicks) ? 1 : 0);
	}
}

BUILT_IN_FUNCTION(function_chops, word)
{
	char		*channel;

	channel = next_func_arg(word, &word);
	return create_chops_list(channel, from_server);
}

BUILT_IN_FUNCTION(function_nochops, word)
{
	char		*channel;

	channel = next_func_arg(word, &word);
	return create_nochops_list(channel, from_server);
}

/* Worked over by jfn on 3/20/97.  If it breaks, yet all me. */
BUILT_IN_FUNCTION(function_key, word)
{
	char		*channel;
	char    	*retval = (char *) 0;
	const char 	*key;

	do
	{
		channel = next_func_arg(word, &word);
		if ((!channel || !*channel) && retval)
			break;

		key = get_channel_key(channel, from_server);
		malloc_strcat_word(&retval, space, (key && *key) ? key : "*", DWORD_DWORDS);
	}
	while (word && *word);

	RETURN_MSTR(retval);
}

/*
 * Based on a contribution made a long time ago by wintrhawk
 */
/* Worked over by jfn on 3/20/97.  If it breaks, yet all me. */
BUILT_IN_FUNCTION(function_channelmode, word)
{
	char	*channel;
	char    *retval = (char *) 0;
	const char	*mode;

	do
	{
		channel = next_func_arg(word, &word);
		if ((!channel || !*channel) && retval)
			break;

		mode = get_channel_mode(channel, from_server);
		malloc_strcat_word(&retval, space, (mode && *mode) ? mode : "*", DWORD_DWORDS);
	}
	while (word && *word);

	RETURN_MSTR(retval);
}



BUILT_IN_FUNCTION(function_revw, words)
{
	char *retval = NULL;

	while (words && *words)
		malloc_strcat_word(&retval, space, last_arg(&words, DWORD_DWORDS), DWORD_DWORDS);

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_reverse, words)
{
	char *	retval;
	int	retval_size;
	char	*x, *y, *p, *r;
	ptrdiff_t	offset;

	retval_size = strlen(words);
	retval = new_malloc(retval_size + 1);
	r = retval;

	/* Start at the end of the string */
	x = words + strlen(words);

	/* Walk back each code point from the end... */
	while (p = x, (previous_code_point2(words, x, &offset)))
	{
		x += offset;

		/* Save our place */
		y = x;

		/* Copy all bytes for this code point */
		while (x < p)
			*r++ = *x++;

		/* Restore our place */
		x = y;
	}

	*r = 0;
	return retval;
}

/*
 * To save time, try to precalc the size of the output buffer.
 * jfn 03/18/98
 */
BUILT_IN_FUNCTION(function_jot, input)
{
	double  start 	= 0;
	double  stop 	= 0;
	double  interval = 1;
	double  counter;
	char	*retval 	= NULL;
	char *	ugh;

	ugh = alloca(100);

        GET_FLOAT_ARG(start,input)
        GET_FLOAT_ARG(stop, input)
        if (input && *input)
                GET_FLOAT_ARG(interval, input)
        else
                interval = 1.0;

	if (interval == 0)
		RETURN_EMPTY;
        if (interval < 0) 
                interval = -interval;

        if (start < stop)
	{
		for (counter = start; 
		     counter <= stop; 
		     counter += interval)
		{
			snprintf(ugh, 99, "%f", counter);
			canon_number(ugh);
			malloc_strcat_word(&retval, space, ugh, DWORD_NO);
		}
	}
        else
	{
		for (counter = start; 
		     counter >= stop; 
		     counter -= interval)
		{
			snprintf(ugh, 99, "%f", counter);
			canon_number(ugh);
			malloc_strcat_word(&retval, space, ugh, DWORD_NO);
		}
	}

	RETURN_MSTR(retval);
}

char *function_shiftbrace (char *word)
{
	char    *value = (char *) 0;
	char    *var    = (char *) 0;
	char	*retval 	= (char *) 0;
	char    *placeholder;
	char 	*oof;

	GET_FUNC_ARG(var, word);
	if (!var || !*var)
		RETURN_EMPTY;

	placeholder = value = get_variable(var);
	if ((oof = next_expr(&value, '{')) == NULL)
	{
		new_free(&placeholder);
		RETURN_EMPTY;
	}
	retval = malloc_strdup(oof);
	add_var_alias(var, value, 0);

	new_free(&placeholder);
	RETURN_MSTR(retval);
}

char *function_shift (char *word)
{
	char    *value = (char *) 0;
	char    *var    = (char *) 0;
	char	*retval 	= (char *) 0;
	char *	free_it = NULL;

	GET_FUNC_ARG(var, word);
	upper(var);
	free_it = value = get_variable(var);

	retval = malloc_strdup(next_func_arg(value, &value));
	if (var)
		add_var_alias(var, value, 0);
	new_free(&free_it);
	RETURN_MSTR(retval);
}

/*
 * Usage: $unshift(<lval> <text>)
 * Note that <lval> and <text> are not <word> or <word list>, so the
 * rules governing double quotes and spaces and all that don't apply.
 * If <lval> has an unacceptable character, the false value is returned.
 */
char *function_unshift (char *word)
{
	char    *value = (char *) 0;
	char    *var    = (char *) 0;
	char	*retval  = (char *) 0;

	/* XXX Is this right? */
	RETURN_IF_EMPTY(word);

	var = word;
	word = after_expando(word, 1, NULL);

	if (isspace(*word))
		*word++ = 0;
	/* If the variable has an unacceptable character, punt */
	else if (!*var || *word)
		RETURN_EMPTY;

	upper(var);
	value = get_variable(var);
	if (!*word)
		return value;

	malloc_strcat_word(&retval, space, word, DWORD_DWORDS);
	malloc_strcat_wordlist(&retval, space, value);

	add_var_alias(var, retval, 0);
	new_free(&value);
	RETURN_MSTR(retval);
}

/*
 * Usage: $push(<lval> <text>)
 * Note that <lval> is an <lval> and not a <word> so it doesn't
 * honor double quotes and you can't have invalid characters in it.
 * If there is a syntax error, the false value is returned.  Note
 * that <text> is <text> and not <word list> so you can't put double
 * quotes in there, either.
 */
char *function_push (char *word)
{
	char    *value = (char *) 0;
	char    *var    = (char *) 0;

	/* XXX Is this right? */
	RETURN_IF_EMPTY(word);

	var = word;
	word = after_expando(word, 1, NULL);

	if (isspace(*word))
		*word++ = 0;
	/* If the variable has an unacceptable character, punt */
	else if (*word)
		RETURN_EMPTY;

	upper(var);
	value = get_variable(var);
	if (!*word)
		RETURN_MSTR(value);

	malloc_strcat_word(&value, space, word, DWORD_DWORDS);
	add_var_alias(var, value, 0);
	RETURN_MSTR(value);
}

char *function_pop (char *word)
{
	char *value	= (char *) 0;
	char *var	= (char *) 0;
	char *pointer	= (char *) 0;
	char *blech     = (char *) 0;
	char *free_it = NULL;

	GET_FUNC_ARG(var, word);
	upper(var);
	free_it = value = get_variable(var);
	if (!value || !*value)
	{
		new_free(&free_it);
		RETURN_EMPTY;
	}

	pointer = last_arg(&value, DWORD_DWORDS);
	if (!value)
		value = endstr(pointer);

	/* 
	 * because pointer points to value, we *must* make a copy of it
	 * *before* we free value! (And we cant forget to free value, either)
	 */
	blech = malloc_strdup(pointer);
	add_var_alias(var, value, 0);
	new_free(&free_it);
	return blech;
}


/* 
 * Search and replace function --
 * Usage:   $sar(c/search/replace/data)
 * Commands:
 *		r - treat data as a variable name and 
 *		    return the replaced data to the variable
 * 		g - Replace all instances, not just the first one
 *  The delimiter may be any character that is not a command (typically /)
 *  The delimiter MUST be the first character after the command
 *  Returns empty string on syntax error
 *  Returns 'data' if 'search' is of zero length.
 *
 * Note: Last rewritten on December 2, 1999
 * Rewritten again on Feb 14, 2005 based on function_msar.
 */
BUILT_IN_FUNCTION(function_sar, input)
{
	int	variable = 0, 
		global = 0, 
		case_sensitive = 0;
	int	delimiter;
	char *	last_segment;
	char *	text;
	char *	after;
	char *	workbuf = NULL;
	char *	search;
	char *	replace;

	/*
	 * Scan the leading part of the argument list, slurping up any
	 * options, and grabbing the delimiter character.  If we don't
	 * come across a delimiter, then just end abruptly.
	 */
	for (;; input++)
	{
		if (*input == 'r')
			variable = 1;
		else if (*input == 'g')
			global = 1;
		else if (*input == 'i')
			case_sensitive = 0;
		else if (*input == 'c')
			case_sensitive = 1;
		else if (!*input)
			RETURN_EMPTY;
		else
		{
			ptrdiff_t	offset;

			while ((delimiter = next_code_point2(input, &offset, 0)) == -1)
				input++;
			input += offset;
			break;
		}
	}

	/*
	 * "input" contains a pair of strings like:
	 *	search<delim>replace[<delim>|<eol>]
	 *
	 * If we don't find a pair, then perform no substitution --
	 * just bail out right here.
	 */
	search = next_in_div_list(input, &after, delimiter);
	RETURN_IF_EMPTY(search);
	replace = next_in_div_list(after, &after, delimiter);
/*	RETURN_IF_EMPTY(replace); */

	/* 
	 * The last segment is either a text string, or a variable.  If it
	 * is a variable, look up its value.
	 */
	last_segment = after;
	RETURN_IF_EMPTY(last_segment);

	if (variable == 1) 
		text = get_variable(last_segment);
	else
		text = malloc_strdup(last_segment);

	workbuf = substitute_string(text, search, replace, 
					case_sensitive, global);
	new_free(&text);

        if (variable) 
                add_var_alias(last_segment, workbuf, 0);
	return workbuf;
}

BUILT_IN_FUNCTION(function_center, word)
{
	size_t  fieldsize,
		stringlen,
		cols,		/* Apparently "columns" is taken */
		pad;
	char    *padc;
	char	*copy;

	/* The width they want */
	GET_INT_ARG(fieldsize, word)

	/* 
	 * XXX This is copied from function_printlen(). 
	 * This should probably be a generic operation.
	 */
        copy = new_normalize_string(word, 2, NORMALIZE); 
        cols = output_with_count(copy, 0, 0);
	stringlen = strlen((char *)copy);
        new_free(&copy);

	/* The string is wider than the field, just return it */
	if (cols > fieldsize)
		RETURN_STR(word);

	/*
	 * Calculate how much space we need.
	 * For a string N columns wide, centered in a field of length X,
	 * N / 2 is the size of the string in each half of the field;
	 * (X - N) / 2 is the size of the space in each half of the field;
	 * Therefore, the size of the field is:
	 *      N + ((X - N) / 2)
	 *
	 * Since the string may be utf8, we must use the column count to
	 * determine how many bytes to add; but we must use the actual 
	 * string length to decide how big the result is.
	 */
	pad = stringlen + ((fieldsize - cols) / 2);
	padc = (char *)new_malloc(pad + 1);
	snprintf(padc, pad + 1, "%*s", (int)pad, word);  /* Right justify it */
	return padc;
}

/* 
 * Usage: $fix_width(<width> <l, c, r> "<fill char>" <string>)
 * Returns: A string exactly <width> columns wide.
 * Arguments:
 *   $0  - How many columns the resulting string should be
 *   $1  - Justification - left, center, or right
 *   $2  - Character to use if the string is too short (always a dword)
 *   $3- - The string to format
 *
 * Note: The resulting string is always exactly <width> columns long.
 * If the string is too long, it will be truncated in accordance with
 * the justification (ie, 'l' means the end of the string is truncated)
 */
BUILT_IN_FUNCTION(function_fix_width, word)
{
        int 	width;
        char *	justify;
	int	justifynum = -1;
	char *	fillchar_str;
	int	fillchar;
        char *	retval;
	ptrdiff_t	offset;

        GET_INT_ARG(width, word);
	if (width < 0 || !*word)
                RETURN_EMPTY;

        GET_FUNC_ARG(justify, word);
	if (!my_strnicmp(justify, "left", 1))
		justifynum = -1;
	else if (!my_strnicmp(justify, "center", 1))
		justifynum = 0;
	else if (!my_strnicmp(justify, "right", 1))
		justifynum = 1;
	else
		RETURN_EMPTY;

	GET_DWORD_ARG(fillchar_str, word);
	fillchar = next_code_point2(fillchar_str, &offset, 1);

	retval = fix_string_width(word, justifynum, fillchar, width, 1);
	RETURN_MSTR(retval);
}

/*
 * Why does this look so much like cpindex?
 * Because code points can take up different sizes.
 * So if the user tries to split on a 2-byte code point, we can't
 * just replace it with one space -- or two spaces -- in place!
 * No, we have to copy the whole string, byte by byte to do it right.
 */
BUILT_IN_FUNCTION(function_split, word)
{
	char 	*	search;
	int		inverted = 0;
	char *		retval;
	char *	r;
const	char	*p, *s;
	int		c, d;
	int		found;
	ptrdiff_t	offset, offset2;

	/* 
	 * What chars does the user want converted to space? 
	 * This has "sindex" semantics -- so a leading ^ inverts the set 
	 */
	GET_DWORD_ARG(search, word)
	if (*search == '^')
	{
		inverted = 1;
		search++;
	}

	/* The return value will not be shorter than the input */
	retval = new_malloc(strlen(word) + 1);
	r = (char *)retval;

	/* For each code point in the source string... */
	p = word;
	while ((c = next_code_point2(p, &offset, 1)))
	{
		/* Look for that same code point in the search string */
		found = 0;
		s = search;
		while ((d = next_code_point2(s, &offset2, 1)))
		{
			if (c == d)
			{
				found = 1;
				break;
			}
			s += offset2;
		}

		/* If we found a match, put a space here. */
		if (found != inverted)
			*r++ = ' ';
		/* Otherwise, copy the code point over */
		else
		{
			char *utf8str;
			char *x;

			utf8str = alloca(16);
			ucs_to_utf8(c, (char *)utf8str, 16);
			for (x = utf8str; *x; x++)
				*r++ = *x;
		}
		p += offset;
	}

	*r = 0;
	return retval;
}

/*
 * This function converts an input word list into a string, where each word
 * of the input string must be a cardinal number in base 10 (0-255) or base 16
 * (0x00-0xFF -- including the leading "0x"!).  The output string is the 
 * sequence of bytes represented by the catenation of each of these cardinal
 * numbers.
 *
 * An invalid input word will be converted to 0 by my_atol() which results in
 * a zero byte, which terminates the string.  Therefore, any invalid word
 * in the input implicitly ends the return value.  You should not depend on
 * this behavior because in the future invalid words may be skipped rather than
 * converted to nul bytes.
 *
 * Example:
 * $chr(104 105 33) returns "hi!"
 */
BUILT_IN_FUNCTION(function_chr, word)
{
	char *	aboo = NULL;
	char *	ack;
	char *	blah;
	size_t	bytes = 0;
	size_t	cnt;
	char 	*x;
	char *	utf8str;
	int	code_point;

	cnt = count_words(word, DWORD_DWORDS, "\"");
	aboo = ack = (char *)new_malloc(cnt * 6 + 7);
	utf8str = alloca(16);

	while ((blah = next_func_arg(word, &word)))
	{
		if (blah[0] == 'U' && blah[1] == '+')
		{
			blah += 2;
			code_point = strtol(blah, &x, 16);

			/* If it's invalid, skip it */
			if (blah == x)
				continue;

			/* Otherwise, convert to utf8 */
			ucs_to_utf8(code_point, utf8str, 16);
			for (x = utf8str; *x; x++)
			{
				*ack++ = *x;
				bytes++;
			}
		}
		else
		{
			long	v = my_atol(blah);
			if (v >= 0 && v <= 255)
			{
				*ack++ = (char)(unsigned char)v;
				bytes++;
			}
		}

		if (bytes >= (cnt * 6))
			break;
	}

	*ack = 0;
	RETURN_MSTR(aboo);
}

/*
 * This function converts an input word list into a string, where each word
 * of the input string must be a cardinal number in base 10 (0-255) or base 16
 * (0x00-0xFF -- including the leading "0x"!).  The output string is the CTCP
 * ENQUOTED  sequence of bytes represented by the catenation of each of these 
 * cardinal numbers.
 *
 * An invalid input word will be converted to 0 by my_atol() which results in
 * a zero byte.  You should not depend on this behavior because in the future 
 * invalid words may be skipped rather than converted to nul bytes.
 *
 * Example:
 * $chr(104 105 33 0 134 104 105 33 0) returns "hi\0\\hi!\0"
 *	because the string undergoes CTCP QUOTING before being returned.
 *
 * XXX This is a clone of function_chr() except for the transformation
 * at the end.  How bogus.
 */
BUILT_IN_FUNCTION(function_chrq, word)
{
	char *	aboo = NULL;
	char *	ack;
	char *	blah;
	size_t	bytes = 0;
	size_t	cnt;
	char 	*x;
	char *	utf8str;
	int	code_point;
	char	*ret;

	cnt = count_words(word, DWORD_DWORDS, "\"");
	ack = aboo = new_malloc(cnt * 6 + 7);
	utf8str = alloca(16);

	while ((blah = next_func_arg(word, &word)))
	{
		if (blah[0] == 'U' && blah[1] == '+')
		{
			blah += 2;
			code_point = strtol(blah, &x, 16);

			/* If it's invalid, skip it */
			if (blah == x)
				continue;

			/*
			 * As a SPECIAL CASE code point 0 gets copied.
			 */
			if (code_point == 0)
			{
				*ack++ = 0;
				bytes++;
			}
			
			/* Otherwise, convert to utf8 */
			else
			{
			    ucs_to_utf8(code_point, utf8str, 16);
			    for (x = (char *)utf8str; *x; x++)
			    {
				*ack++ = *x;
				bytes++;
			    }
			}
		}
		else
		{
			*ack++ = (char)my_atol(blah);
			bytes++;
		}

		if (bytes >= (cnt * 6))
			break;
	}

	*ack = 0;
	ret = transform_string_dyn("+CTCP", aboo, bytes, NULL);
	new_free(&aboo);

	RETURN_MSTR(ret);
}

/*
 * This function converts an input string into a word list, where each byte
 * of the input string is converted to a cardinal number in base 10 (0-255)
 * and the return value is a word list of such cardinal numbers.
 *
 * This returns byte-by-byte and so it is appropriate if you are working with
 * binary data.  If you are using ordinary text data, I recommend $unicode().
 * Both $ascii() and $unicode() can be reassembled with $chr().
 *
 * Example:
 * $ascii(hi!) returns "104 105 33"
 */
BUILT_IN_FUNCTION(function_ascii, word)
{
	char *aboo = NULL;

	if (!word || !*word)
		RETURN_EMPTY;

	for (; *word; ++word)
		malloc_strcat_wordlist(&aboo, space, ltoa((long)(unsigned char)*word));

	return aboo;
}

/*
 * This function converts an input string into a word list, where each 
 * unicode code point of the input string is converted to a unicode code 
 * point description ("U+xxxx") which you could pass back to $chr(),
 * and the return value is a word list of such descriptions.
 * Invalid code points are discarded.
 *
 * If you need byte-by-byte handling (because the string is not a unicode
 * text string), use $ascii().
 *
 * Example:
 * $unicode(hi!) returns "U+0068 U+0069 U+0021"
 */
BUILT_IN_FUNCTION(function_unicode, word)
{
	char *		aboo = NULL;
	const char *	s;
	int		code_point;
	char *		result;
	ptrdiff_t	offset;

	if (!word || !*word)
		RETURN_EMPTY;

	result = alloca(9);
	s = word;
	while ((code_point = next_code_point2(s, &offset, 0)))
	{
		/* Skip invalid bytes/sequences */
		if (code_point == -1)
		{
			s++;
			continue;
		}
		snprintf(result, 9, "U+%04X", code_point);
		malloc_strcat_wordlist(&aboo, space, result);
		s += offset;
	}

	RETURN_MSTR(aboo);
}

/*
 * This function converts a CTCP ENCODED input string into a word list, where
 * each byte of the input string is converted to a cardinal number in base 10
 * (0-255) and the return value is a word list of such cardinal numbers.
 *
 * Example:
 * $ascii(hi!) returns "104 105 33"   of course
 * $ascii(hi!\0\\hi!\0)  returns "104 105 33 0 134 104 105 33 0"
 *	because the string undergoes CTCP DEQUOTING first.
 *	-- Be careful: the CTCP QUOTE character (\) is the same as ircII's
 *	   quote character, so you can quickly get into quoting hell here.
 */
BUILT_IN_FUNCTION(function_asciiq, word)
{
	char	*aboo = NULL, *free_it;

	if (!word || !*word)
		RETURN_EMPTY;

	/* The CTCP enquoting is intentional... */
	free_it = word = transform_string_dyn("-CTCP", word, 0, NULL);
	RETURN_IF_EMPTY(word);

	for (; word && *word; word++)
	{
		malloc_strcat_wordlist(&aboo, space, ltoa((long)(unsigned char)*word));
	}

	new_free(&free_it);
	return aboo;
}

BUILT_IN_FUNCTION(function_which, word)
{
	char *file1;
	Filename result;
	const char *path;

	GET_DWORD_ARG(file1, word);
	if (word && *word)
		path = word;
	else
		path = get_string_var(LOAD_PATH_VAR);

	if (path_search(file1, path, result))
		RETURN_EMPTY;

	RETURN_FSTR(result);
}


BUILT_IN_FUNCTION(function_isalpha, words)
{
	if (((*words >= 'a') && (*words <= 'z')) ||
	    ((*words >= 'A') && (*words <= 'Z')))
		RETURN_INT(1);
	else
		RETURN_INT(0);
}

BUILT_IN_FUNCTION(function_isdigit, words)
{
	if (((*words >= '0') && (*words <= '9')) ||
	    ((*words == '-') && ((*(words+1) >= '0') && (*(words+1) <= '9'))))
		RETURN_INT(1);
	else
		RETURN_INT(0);
}

BUILT_IN_FUNCTION(function_open, words)
{
	char *filename;
	GET_DWORD_ARG(filename, words);
	GET_FUNC_ARG(words, words); /* clobbers remaining args */

	if (!words || !*words)
		RETURN_EMPTY;
	else if (!my_stricmp(words, "R"))
		RETURN_INT(open_file_for_read(filename));
	else if (!my_stricmp(words, "W"))
		RETURN_INT(open_file_for_write(filename, "a"));
	else
		RETURN_INT(open_file_for_write(filename, words));
}

BUILT_IN_FUNCTION(function_close, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_close(my_atol(next_func_arg(words, &words))));
}	

BUILT_IN_FUNCTION(function_write, words)
{
	char *	fdc;
	char *	target;
	int	retval;


	GET_FUNC_ARG(fdc, words);
	if (is_number(fdc) || 
		( (*fdc == 'w' || *fdc == 'W' || 
		   *fdc == 'l' || *fdc == 'L' ) &&
			is_number(fdc + 1)))
	{
		target = alloca(1024);
		snprintf(target, 1024, "@%s", fdc);
		retval = target_file_write(target, words);
		RETURN_INT(retval);
	}
	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_writeb, words)
{
	int	retval = 0;
	char *	fdc;

	GET_FUNC_ARG(fdc, words);

	/* We don't use target_file_write() for biary data. */

	if (is_number(fdc))
		retval = file_writeb(0, my_atol(fdc), words);
	else if ((*fdc == 'w' || *fdc == 'W') && is_number(fdc + 1))
		retval = file_writeb(1, my_atol(fdc + 1), words);
	else if ((*fdc == 'l' || *fdc == 'L') && is_number(fdc + 1))
		retval = file_writeb(2, my_atol(fdc + 1), words);
	else
		RETURN_EMPTY;

	RETURN_INT(retval);
}

#define MAX_READB_BYTES (16L * 1024 * 1024)
BUILT_IN_FUNCTION(function_read, words)
{
	char *fdc = NULL, *numb = NULL;

	GET_FUNC_ARG(fdc, words);
	if (words && *words)
		GET_FUNC_ARG(numb, words);

	if (numb)
	{
		long	n = my_atol(numb);

		/* A negative count would become a huge size_t */
		if (n <= 0)
			RETURN_EMPTY;
		if (n > MAX_READB_BYTES)
			n = MAX_READB_BYTES;
		return file_readb(my_atol(fdc), (size_t)n);
	}
	else
		return file_read(my_atol(fdc));
}

BUILT_IN_FUNCTION(function_seek, words)
{
	int	fdc;
	off_t	numb;
	char *	whence = NULL;

	GET_INT_ARG(fdc, words);
	GET_INT_ARG(numb, words);
	GET_FUNC_ARG(whence, words);

	RETURN_INT(file_seek(fdc, numb, whence));
}

BUILT_IN_FUNCTION(function_eof, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_eof(my_atol(next_func_arg(words, &words))));
}

BUILT_IN_FUNCTION(function_error, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_error(my_atol(next_func_arg(words, &words))));
}

BUILT_IN_FUNCTION(function_skip, words)
{
	int arg1, arg2 = 1;
	GET_INT_ARG(arg1, words);
	if (words && *words)
		GET_INT_ARG(arg2, words);
	RETURN_INT(file_skip(arg1, arg2));
}

BUILT_IN_FUNCTION(function_tell, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_tell(my_atol(next_func_arg(words, &words))));
}

BUILT_IN_FUNCTION(function_isfilevalid, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_valid(my_atol(next_func_arg(words, &words))));
}

BUILT_IN_FUNCTION(function_rewind, words)
{
	RETURN_IF_EMPTY(words);
	RETURN_INT(file_rewind(my_atol(next_func_arg(words, &words))));
}

BUILT_IN_FUNCTION(function_ftruncate, words)
{
	off_t	length;
	char	*ret = NULL;

	GET_INT_ARG(length, words);
	if (truncate(words, length))
		ret = strerror(errno);
	RETURN_STR(ret);
}

BUILT_IN_FUNCTION(function_iptoname, words)
{
	char *	ret;

	ret = alloca(256);
	*ret = 0;
	paddr_to_hostname(words, ret, 256);
	RETURN_FSTR(ret);		/* Dont put function call in macro! */
}

BUILT_IN_FUNCTION(function_nametoip, words)
{
	char *	ret;

	ret = alloca(256);
	*ret = 0;
	hostname_to_paddr(words, ret, 256);
	RETURN_FSTR(ret);		/* Dont put function call in macro! */
}

BUILT_IN_FUNCTION(function_convert, words)
{
	char *	ret;

	ret = alloca(256);
	*ret = 0;
	one_to_another(AF_INET, words, ret, 256);
	RETURN_FSTR(ret);		/* Dont put function call in macro! */
}

/*
 * $tr([delim][chars-out][delim][chars-in][delim][text])
 *
 * For the string [text], replace any instances of any character
 * in [chars-out] with the corresponding character in [chars-in].
 *
 * Example:
 *	$tr(/abc/def/happy happy job job/)
 * Means apply these transforms:
 *	a -> d
 *	b -> e
 *	c -> f
 * So the result is:
 *	hdppy hdppy joe joe
 *
 * This is *NOT* case insensitive, like you might expect.  Oh well!
 */

BUILT_IN_FUNCTION(function_translate, input)
{
	int	delim, 
		codepoint;
	char *	s;
	char *	p;
	char 	*chars_in, 
		*chars_out;
	char *	text;
	char	*retval, 
		*r;
	int	char_out, 
		char_in, 
		final_char_in;
	char *	utf8str;
	ptrdiff_t	offset;

	RETURN_IF_EMPTY(input);

	/* 
	 * The first CP we see is the delimiter. 
	 * By convention, this is a slash ('/'), but it doesn't have to be.
	 */
	s = input;
	while ((delim = next_code_point2(s, &offset, 0)) == -1)
		s++;
	s += offset;

	/*
	 * The chars to swap out begin after the delim.
	 */
	chars_out = s;

	/*
	 * Now we look for the next delim...
	 */
	for (;;)
	{
		p = s;
		while ((codepoint = next_code_point2(s, &offset, 0)) == -1)
			s++;
		s += offset;

		if (codepoint == 0)
			RETURN_EMPTY;

		/* 
		 * Since the delim might be multiple bytes,
		 * we keep a pointer to the start of each CP.
		 * If we find the delim, we null out the first
		 * byte.
		 */
		if (codepoint == delim)
		{
			*p = 0;
			break;
		}
	}

	/*
	 * The chars to swap in begin after the delim.
	 */
	chars_in = s;

	/*
	 * Now we look for the final delim...
	 */
	for (;;)
	{
		p = s;
		while ((codepoint = next_code_point2(s, &offset, 0)) == -1)
			s++;
		s += offset;
		if (codepoint == 0)
			RETURN_EMPTY;

		/* 
		 * Since the delim might be multiple bytes,
		 * we keep a pointer to the start of each CP.
		 * If we find the delim, we null out the first
		 * byte.
		 */
		if (codepoint == delim)
		{
			*p = 0;
			break;
		}
	}

	text = s;

	/*
	 * The worst case is replacing every byte in 'text' with a 
	 * 6 byte utf8 code point.  
	 */
	r = retval = new_malloc(strlen((char *)text) * 6 + 6);
	utf8str = alloca(16);

	/*
	 * Now we walk every code point in text, deciding what to do.
	 */
	for (;;)
	{
		while ((codepoint = next_code_point2(text, &offset, 0)) == -1)
			text++;
		text += offset;

		/* The only way out is when we get the final nul. */
		if (codepoint == 0)
		{
			*r = 0;
			RETURN_MSTR(retval);
		}

		/*
		 * For each byte, determine whether it is in the 'chars_out'
		 * string.  If it is, replace it with the corresponding
		 * byte in 'chars_in'
		 *
		 * XXX IMPORTANT!  We depend strongly on next_code_point()
		 * refusing to walk off the end of a string here to handle
		 * cases where the chars_out is shorter than chars_in.
		 * The effect is that the "replaced" character is a nul,
		 * which removes the character.  If next_code_point() ever
		 * stops doing that, this will need to be rewritten.
		 */
		s = chars_out;
		p = chars_in;
		final_char_in = 0;
		for (;;)
		{
			ptrdiff_t	char_out_offset, char_in_offset;

			char_out = next_code_point2(s, &char_out_offset, 1);
			char_in = next_code_point2(p, &char_in_offset, 1);
			s += char_out_offset;
			p += char_in_offset;

			/*
			 * The historical (and defined) behavior is that
			 * every character in 'char_out' maps to a character
			 * in 'char_in' and whenever 'char_in' is shorter
			 * than 'char_out', it shall be extended with its 
			 * final character.
			 *
			 * For example:
			 *	$tr(/abcde/xyz/tasty cakes/)
			 * behaves as though it were:
			 *	$tr(/abcde/xyzzz/tasty cakes/)
			 */
			if (char_in == 0)
				char_in = final_char_in;
			else
				final_char_in = char_in;

			/* 
			 * This CP was not in 'char_out' -- copy it.
			 */
			if (char_out == 0)
				break;
			/*
			 * The CP was found -- change it to the right one.
			 */
			else if (codepoint == char_out)
			{
				codepoint = char_in;
				break;
			}
		}

		/*
		 * Convert the code point back to a string and copy it in.
		 */
		ucs_to_utf8(codepoint, (char *)utf8str, 16);
		s = (char *)utf8str;
		while (*s)
			*r++ = *s++;
	}
}

BUILT_IN_FUNCTION(function_server_version, word)
{
	RETURN_STR("2.8");
}

BUILT_IN_FUNCTION(function_unlink, words)
{
	Filename expanded;
	int 	failure = 0;

	memset(expanded, 0, sizeof(expanded));
	while (words && *words)
	{
		char *fn = new_next_arg(words, &words);
		if (!fn || !*fn)
			fn = words, words = NULL;
		if (expand_twiddle(fn, expanded))
			failure++;
		else if (unlink(expanded))
			failure++;
	}

	RETURN_INT(failure);
}

BUILT_IN_FUNCTION(function_rename, words)
{
	char *	filename1,
	     *	filename2;
	Filename expanded1;
	Filename expanded2;

	GET_DWORD_ARG(filename1, words)
	if (expand_twiddle(filename1, expanded1))
		RETURN_INT(-1);

	GET_DWORD_ARG(filename2, words)
	if (expand_twiddle(filename2, expanded2))
		RETURN_INT(-1);

	RETURN_INT(rename(expanded1, expanded2));
}

BUILT_IN_FUNCTION(function_rmdir, words)
{
	Filename expanded;
	int 	failure = 0;

	memset(expanded, 0, sizeof(expanded));
	while (words && *words)
	{
		char *fn = new_next_arg(words, &words);
		if (!fn || !*fn)
			fn = words, words = NULL;
		if (expand_twiddle(fn, expanded))
			failure++;
		else if (rmdir(expanded))
			failure++;
	}

	RETURN_INT(failure);
}

BUILT_IN_FUNCTION(function_truncate, words)
{
	int	num = 0;
	double	value = 0;
	char *	buffer;
	char *	format;

	GET_INT_ARG(num, words);
	GET_FLOAT_ARG(value, words);

	buffer = alloca(BIG_BUFFER_SIZE + 1);
	format = alloca(1024);

	if (num < 0)
	{
		double	foo;
		int	end;

		snprintf(format, 1024, "%%.%de", -num-1);
		snprintf(buffer, BIG_BUFFER_SIZE, format, value);
		foo = atof(buffer);
		snprintf(buffer, BIG_BUFFER_SIZE, "%f", foo);
		end = strlen(buffer) - 1;
		if (end == 0)
			RETURN_EMPTY;
		while (buffer[end] == '0')
			end--;
		if (buffer[end] == '.')
			end--;
		buffer[end+1] = 0;
	}
	else 
	{
		snprintf(format, 1024, "%%10.%dlf", num);
		snprintf(buffer, BIG_BUFFER_SIZE, format, value);
	}

	while (*buffer && isspace(*buffer))
		ov_strcpy2(buffer, 1);

	RETURN_FSTR(buffer);
}


/*
 * Apprantly, this was lifted from a CS client.  I reserve the right
 * to replace this code in future versions. 
 */
/*
	I added this little function so that I can have stuff formatted
	into days, hours, minutes, seconds; but with d, h, m, s abreviations.
		-Taner
*/

BUILT_IN_FUNCTION(function_tdiff2, input)
{
	time_t	ltime;
	time_t	days,
		hours,
		minutes,
		seconds;
	char *	tmp;
	char	*tstr;
	size_t	size;

	GET_INT_ARG(ltime, input);

	seconds = ltime % 60;
	ltime = (ltime - seconds) / 60;
	minutes = ltime%60;
	ltime = (ltime - minutes) / 60;
	hours = ltime % 24;
	days = (ltime - hours) / 24;

	tmp = alloca(80);
	tstr = tmp;
	size = 80;

	if (days)
	{
		snprintf(tstr, size, "%ldd ", (long)days);
		size -= strlen(tstr);
		tstr += strlen(tstr);
	}
	if (hours)
	{
		snprintf(tstr, size, "%ldh ", (long)hours);
		size -= strlen(tstr);
		tstr += strlen(tstr);
	}
	if (minutes)
	{
		snprintf(tstr, size, "%ldm ", (long)minutes);
		size -= strlen(tstr);
		tstr += strlen(tstr);
	}
	if (seconds || (!days && !hours && !minutes))
		snprintf(tstr, size, "%lds", (long)seconds);
	else
		*--tstr = 0;	/* chop off that space! */

	RETURN_FSTR(tmp);
}

/* 
 * The idea came from a CS client.  I wrote this from scratch, though.
 */
BUILT_IN_FUNCTION(function_utime, input)
{
	Timespec tp;

	get_time(&tp);
	return malloc_sprintf(NULL, INTMAX_FORMAT" %ld", (intmax_t)tp.tv_sec, 
							 (long)(tp.tv_nsec / 1000));
}


/*
 * This inverts any ansi sequence present in the string
 * from: Scott H Kilau <kilau@prairie.NoDak.edu>
 */
BUILT_IN_FUNCTION(function_stripansi, input)
{
	char	*cp;

	for (cp = input; *cp; cp++)
		/* Strip anything from 14 - 33, except ^O and ^V */
		if (*cp < 32 && *cp > 13)
			if (*cp != 15 && *cp != 22)
				*cp = (*cp & 127) | 64;

	RETURN_STR(input);
}

BUILT_IN_FUNCTION(function_numwords, input)
{
	RETURN_INT(count_words(input, DWORD_DWORDS, "\""));
}

BUILT_IN_FUNCTION(function_strlen, input)
{
	RETURN_INT(quick_code_point_count(input));
}

BUILT_IN_FUNCTION(function_aliasctl, input)
{
	return aliasctl(input);
}



/* 
 * Next two contributed by Scott H Kilau (sheik), who for some reason doesnt 
 * want to take credit for them. *shrug* >;-)
 *
 * Deciding not to be controversial, im keeping the original (contributed)
 * semantics of these two functions, which is to return 1 on success and
 * -1 on error.  If you dont like it, then tough. =)  I didnt write it, and
 * im not going to second guess any useful contributions.
 */
BUILT_IN_FUNCTION(function_fexist, words)
{
        Filename expanded;
	char	*filename;

	if (!(filename = new_next_arg(words, &words)))
		filename = words;

	if (!filename || !*filename)
		RETURN_INT(-1);

	if (normalize_filename(filename, expanded))
		RETURN_INT(-1);

	if (access(expanded, R_OK) == -1)
		RETURN_INT(-1);

	RETURN_INT(1);
}

BUILT_IN_FUNCTION(function_fsize, words)
{
	Filename expanded;
	char *	filename;

	if (!(filename = new_next_arg(words, &words)))
		filename = words;

	if (!filename || !*filename)
		RETURN_INT(-1);

	if (normalize_filename(filename, expanded))
		RETURN_INT(-1);

	RETURN_INT(file_size(expanded));
}

BUILT_IN_FUNCTION(function_info, words)
{
	char *which;
	extern char *info_c_sum;

	GET_FUNC_ARG(which, words);

	     if (!my_strnicmp(which, "C", 1))
		RETURN_STR(compile_info);
	else if (!my_strnicmp(which, "I", 1))
		RETURN_INT(commit_id);
	else if (!my_strnicmp(which, "M", 1))
		RETURN_INT(1);		/* New math parser only */
	else if (!my_strnicmp(which, "O", 1))
		RETURN_FSTR(compile_time_options);
	else if (!my_strnicmp(which, "S", 1))
		RETURN_STR(info_c_sum);
	else if (!my_strnicmp(which, "R", 1))
		RETURN_FSTR(ridiculous_version_name);
	else if (!my_strnicmp(which, "V", 1))
		RETURN_FSTR(useful_info);
	else if (!my_strnicmp(which, "W", 1))
		RETURN_INT(1);
	else if (!my_strnicmp(which, "Z:configure_args", 8))
		RETURN_FSTR(configure_args);
	else if (!my_strnicmp(which, "Z:compiler_version", 8))
		RETURN_FSTR(compiler_version);
	else if (!my_strnicmp(which, "Z:final_link", 6))
		RETURN_FSTR(final_link);
	else if (!my_strnicmp(which, "Z:cflags", 6))
		RETURN_FSTR(compile_cflags);
	else if (!my_strnicmp(which, "Z:libs", 6))
		RETURN_FSTR(compile_libs);
	else if (!my_strnicmp(which, "Z", 1)) {
		char *retval;
		retval = malloc_sprintf(NULL,
					"{\"configure_args\": \"%s\","
					" \"compiler_version\": \"%s\","
					" \"final_link\": \"%s\","
					" \"cflags\": \"%s\","
					" \"libs\": \"%s\""
					"}", configure_args, compiler_version, 
					final_link, compile_cflags, compile_libs);
		RETURN_MSTR(retval);
	}
	else
		RETURN_EMPTY;
	/* more to be added as neccesary */
}

BUILT_IN_FUNCTION(function_geom, words)
{
        const char *refnum;
        int  col, li;
	int	window;

        if (!words || !*words)
                refnum = zero;
        else
                GET_FUNC_ARG(refnum, words);

	if (((window = lookup_window(refnum)) < 1))
                RETURN_EMPTY;
        if (get_window_geometry(window, &col, &li))
                RETURN_EMPTY;

        return malloc_sprintf(NULL, "%d %d", col, li);
}

/*
 * This is basically the opposite of $strip().
 * The only difference is the "found" versus "!found"
 * XXX What a shame to have two functions differing by only one byte.
 */
BUILT_IN_FUNCTION(function_pass, input)
{
	char *	search;
	const char 	*s, *p;
	int	c, d;
	int	found;
	char *	result, *r;
	ptrdiff_t	offset;

	GET_DWORD_ARG(search, input);
	RETURN_IF_EMPTY(input);

	r = result = (char *)new_malloc(strlen(input) + 1);

	p = input;
	while ((c = next_code_point2(p, &offset, 1)))
	{
		p += offset;
		found = 0;
		s = search;
		while ((d = next_code_point2(s, &offset, 1)))
		{
			s += offset;
			if (c == d)
			{
				found = 1;
				break;
			}
		}
		if (found)
		{
			char *	utf8str;
			char *	x;

			utf8str = alloca(16);
			ucs_to_utf8(c, (char *)utf8str, 16);
			for (x = utf8str; *x; x++)
				*r++ = *x;
		}
	}
	*r = 0;
	return result;		/* DONT USE RETURN_STR HERE! */
}

BUILT_IN_FUNCTION(function_repeat, words)
{
	int	num;
	size_t	size;
	char *	retval = NULL;

	/*
	 * XXX - This is a brutal, unmerciful, and heinous offense
	 * against all that is good and right in the world.  However,
	 * backwards compatability requires that $repeat(10  ) work,
	 * even though that violates standard practice of word extraction.
	 *
	 * This replaces a GET_INT_ARG(num, words)
	 */
	num = strtoul(words, &words, 10);
	if (*words)
		words++;

	if (num < 1)
		RETURN_EMPTY;

	if (!words)
		RETURN_EMPTY;

	size = strlen(words) * num + 1;

	retval = (char *)new_malloc(size);
	*retval = 0;

	for (; num > 0; num--)
		strlcat(retval, words, size);

	return retval;
}

BUILT_IN_FUNCTION(function_epic, words)
{
	RETURN_INT(1);
}


BUILT_IN_FUNCTION(function_umode, words)
{
	int   servnum;
	const char *ret;

	if (words && *words)
		GET_INT_ARG(servnum, words)
	else
		servnum = from_server;

	ret = get_server_umode(servnum);
	RETURN_STR(ret);		/* Dont pass function call to macro! */
}

BUILT_IN_FUNCTION(function_stricmp, words)
{
	char *	one_;
	char *	two_;
	int	retval;

	GET_DWORD_ARG(one_, words);
	GET_DWORD_ARG(two_, words);
	retval = my_stricmp(one_, two_);
	RETURN_INT(retval);
}

static	char *	sortby_code = NULL;
static	int	sortby_block;

static int sortby_it (const void *val1_, const void *val2_)
{
	char *		args;
	char *		retval;
	intmax_t	retval_int;

	args = NULL;
	if (sortby_block)
	{
		malloc_sprintf(&args, "\"%s\" \"%s\"", 
					*(const char * const *)val1_, 
					*(const char * const *)val2_);
		retval = call_lambda_function(NULL, sortby_code, args);
	}
	else
	{
		malloc_sprintf(&args, "%s(\"%s\" \"%s\")", 
					sortby_code, 
					*(const char * const *)val1_, 
					*(const char * const *)val2_);
		retval = call_function(args, NULL);
	}
	retval_int = strtoimax(retval, NULL, 0);

	new_free(&args);
	new_free(&retval);
	return retval_int;
}

BUILT_IN_FUNCTION(function_sortby, words)
{
	int 	wordc;
	char **	wordl;
	char	*retval;
	char *	code;
	int	block;
	char *	saved_sortby_code;
	int	saved_sortby_block;

	if (*words == '{')
	{
		if (!(code = next_expr(&words, '{'))) 
		{
			yell("$sortby(): Invalid leading code block");
			RETURN_EMPTY;
		}
		block = 1;
	}
	else
	{
		GET_DWORD_ARG(code, words);
		block = 0;
	}

	if (!(wordc = split_wordlist(words, &wordl, DWORD_DWORDS)))
		RETURN_EMPTY;

	saved_sortby_code = sortby_code;
	sortby_code = NULL;
	saved_sortby_block = sortby_block;

	malloc_strcpy(&sortby_code, code);
	sortby_block = block;

	qsort((void *)wordl, wordc, sizeof(char *), sortby_it);
	retval = unsplitw(&wordl, wordc, DWORD_DWORDS);

	new_free(&sortby_code);
	sortby_code = saved_sortby_code;
	sortby_block = saved_sortby_block;
	RETURN_MSTR(retval);
}


static int sort_it (const void *val1, const void *val2)
{
	return my_stricmp(*(const char * const *)val1, *(const char * const *)val2);
}

BUILT_IN_FUNCTION(function_sort, words)
{
	int 	wordc;
	char **wordl;
	char	*retval;

	if (!(wordc = split_wordlist(words, &wordl, DWORD_DWORDS)))
		RETURN_EMPTY;

	qsort((void *)wordl, wordc, sizeof(char *), sort_it);
	retval = unsplitw(&wordl, wordc, DWORD_DWORDS);
	RETURN_MSTR(retval);
}

static int num_sort_it (const void *val1, const void *val2)
{
	const char *oneptr = *(const char * const *)val1;
	const char *twoptr = *(const char * const *)val2;
	char *oneptr_result;
	char *twoptr_result;
	intmax_t v1, v2;

	while (*oneptr && *twoptr)
	{
		while (*oneptr && *twoptr && !(my_isdigit(oneptr)) && !(my_isdigit(twoptr)))
		{
			char cone = tolower(*oneptr);
			char ctwo = tolower(*twoptr);
			if (cone != ctwo)
				return (cone - ctwo);
			oneptr++, twoptr++;
		}

		if (!*oneptr || !*twoptr)
			break;

		/* These casts discard 'const', but do i care? */
		v1 = strtoimax(oneptr, &oneptr_result, 0);
		v2 = strtoimax(twoptr, &twoptr_result, 0);
		if (v1 != v2)
			return (v1 < v2) ? -1 : 1;
		oneptr = oneptr_result;
		twoptr = twoptr_result;
	}
	return (*oneptr - *twoptr);
}

BUILT_IN_FUNCTION(function_numsort, words)
{
	int wordc;
	char **wordl;
	char *retval;

	if (!(wordc = split_wordlist(words, &wordl, DWORD_DWORDS)))
		RETURN_EMPTY;
	qsort((void *)wordl, wordc, sizeof(char *), num_sort_it);
	retval = unsplitw(&wordl, wordc, DWORD_DWORDS);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_glob, word)
{
	char 	*path;
	Filename path2;
	char	*retval = NULL;
	int 	numglobs;
	size_t	i;
	glob_t 	globbers;

	memset(&globbers, 0, sizeof(glob_t));
	while (word && *word)
	{
		char	*freepath = NULL;

		GET_DWORD_ARG(path, word);
		if (!path || !*path)
			path = word, word = NULL;
		else
		{
		   /* The CTCP enquoting is intentional, probably
		    * to do de-\-ing */
		    freepath = path = transform_string_dyn("-CTCP", path, 0, NULL);
		    if (!path || !*path)
		    {
			new_free(&freepath);
			continue;
		    }
		}
		expand_twiddle(path, path2);

		/*
		 * glob() returns 0 (success) or anything else (failure)
		 * It isn't required for "anything else" to be < 0.
		 */
		if ((numglobs = glob(path2, GLOB_MARK, NULL, &globbers)) != 0)
		{
			globfree(&globbers);
			new_free(&freepath);
			continue;
		}

		for (i = 0; i < globbers.gl_pathc; i++)
		{
			if (strpbrk(globbers.gl_pathv[i], " \""))
			{
				size_t size;
				char *b;

				size = strlen(globbers.gl_pathv[i]) + 4;
				b = alloca(size);
				snprintf(b, size, "\"%s\"", globbers.gl_pathv[i]);
				malloc_strcat_wordlist(&retval, space, b);
			}
			else
				malloc_strcat_wordlist(&retval, space, globbers.gl_pathv[i]);
		}
		globfree(&globbers);
		new_free(&freepath);
	}

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_mkdir, words)
{
	Filename expanded;
	int 	failure = 0;

	memset(expanded, 0, sizeof(expanded));
	while (words && *words)
	{
		char *fn = new_next_arg(words, &words);
		if (!fn || !*fn)
			fn = words, words = NULL;
		if (expand_twiddle(fn, expanded))
			failure++;
		else if (mkdir(expanded, 0777))
			failure++;
	}

	RETURN_INT(failure);
}

BUILT_IN_FUNCTION(function_umask, words)
{
	int new_umask;
	GET_INT_ARG(new_umask, words);
	RETURN_INT(umask(new_umask));
}

BUILT_IN_FUNCTION(function_chmod, words)
{
	char 	*filearg, 
		*after;
	int 	fd = -1;
	char 	*perm_s;
	mode_t 	perm;
	Filename expanded;

	GET_DWORD_ARG(filearg, words);
	fd = (int) strtoul(filearg, &after, 0);

	GET_FUNC_ARG(perm_s, words);
	perm = (mode_t) strtol(perm_s, &perm_s, 8);

	if (after != words && *after == 0)
	{
		if (file_valid(fd))
			RETURN_INT(fchmod(fd, perm));
		else
			RETURN_EMPTY;
	}
	else
	{
		if (normalize_filename(filearg, expanded))
			RETURN_INT(-1);

		RETURN_INT(chmod(expanded, perm));
	}
}

BUILT_IN_FUNCTION(function_twiddle, words)
{
	Filename retval;

	*retval = 0;
	expand_twiddle(words, retval);
	RETURN_FSTR(retval);
}


static int unsort_it (const void *v1, const void *v2)
{
	/* This just makes me itch. ;-) */
	return (int)(*(const char * const *)v1 - *(const char * const *)v2);
}
/* 
 * Date: Sun, 29 Sep 1996 19:17:25 -0700
 * Author: Thomas Morgan <tmorgan@pobox.com>
 * Submitted-by: archon <nuance@twri.tamu.edu>
 *
 * $uniq (string of text)
 * Given a set of words, returns a new set of words with duplicates
 * removed.
 * EX: $uniq(one two one two) returns "one two"
 */
BUILT_IN_FUNCTION(function_uniq, word)
{
        char    **list = NULL;
	char *retval = NULL;
        int     listc, listi, listo;

	RETURN_IF_EMPTY(word);
        listc = split_wordlist(word, &list, DWORD_DWORDS);

	/* 'list' is set to NULL if 'word' is empty.  Punt in this case. */
	if (!list)
		RETURN_EMPTY;

#if 1
	/*
	 * This was originally conceved by wd, although his code
	 * never made it into the distribution.
	 *
	 * Sort followed up with a remove duplicates.  Standard stuff,
	 * The unusual way we go about it is due to backwards compatability.
	 *
	 * The major assumption here is that the pointers in list[] are
	 * in ascending order.  Since split_wordlist() works by inserting nuls
	 * into the original string, we can be somewhat secure here.
	 */
	qsort((void *)list, listc, sizeof(char *), sort_it);

	/* Remove _subsequent_ duplicate values wrt the original list
	 * This means, remove the higher valued pointers value.
	 */
	for (listo = 0, listi = 1; listi < listc; listi++) {
		if (sort_it(&list[listi], &list[listo])) {
			listo = listi;
		} else {
			if (list[listi] < list[listo]) {
				*list[listo] = 0;
				listo = listi;
			} else {
				*list[listi] = 0;
			}
		}
	}

	/* We want the remaining words to appear in their original order */
	qsort(list, listc, sizeof(char *), unsort_it);
	retval = unsplitw(&list, listc, DWORD_DWORDS);
#endif

        new_free((char **)&list);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_status, word)
{
	unsigned 	window_refnum;
	int 		status_line;
	char *		retval;

	GET_INT_ARG(window_refnum, word);
	GET_INT_ARG(status_line, word);
	retval = get_window_status_line(window_refnum, status_line);
	RETURN_MSTR(retval);
}

/*
 * Date: Sat, 26 Apr 1997 13:41:11 +1200
 * Author: IceKarma (ankh@canuck.gen.nz)
 * Contributed by: author
 *
 * Usage: $winchan(#channel <server refnum|server name>)
 * Given a channel name and either a server refnum or a direct server
 * name or an effective server name, this function will return the 
 * refnum of the window where the channel is the current channel (on that
 * server if appropriate.)
 *
 * Returns -1 (Too few arguments specified, or Window Not Found) on error.
 */
BUILT_IN_FUNCTION(function_winchan, input)
{
	char *arg1 = NULL;

	if (input && *input)
		GET_FUNC_ARG(arg1, input);

	/*
	 * Return window refnum by channel
	 */
	if (arg1 && is_channel(arg1))
	{
		int 	servnum;
		char 	*chan;
		int	win = -1;

		chan = arg1;
		if (empty(input))
			servnum = from_server;
		else
			servnum = serverdesc_lookup(input);

		/* Now return window for *any* channel. */
		if ((win = get_channel_window(chan, servnum)) >= 1)
			RETURN_INT(get_window_user_refnum(win));

		RETURN_INT(-1);
	}

	/*
	 * Return channel by window refnum/desc
	 */
	else 
	{
		int	win;

		if (arg1 && *arg1)
			win = lookup_window(arg1);
		else
			win = get_window_refnum(0);

		if (win > 0)
			RETURN_STR(get_window_echannel(win));
		RETURN_EMPTY;
	}
}

BUILT_IN_FUNCTION(function_findw, input)
{
	char	*word, *this_word;
	int	word_cnt = 0;

	GET_FUNC_ARG(word, input);

	while (input && *input)
	{
		GET_FUNC_ARG(this_word, input);
		if (!my_stricmp(this_word, word))
			RETURN_INT(word_cnt);

		word_cnt++;
	}

	RETURN_INT(-1);
}

BUILT_IN_FUNCTION(function_findws, input)
{
	char	*word, *this_word;
	int	word_cnt;
	char	*ret = NULL;

	GET_FUNC_ARG(word, input);

	for (word_cnt = 0; input && *input; word_cnt++)
	{
		GET_FUNC_ARG(this_word, input);
		if (!my_stricmp(this_word, word))
			malloc_strcat_word(&ret, space, ltoa(word_cnt), DWORD_NO);
	}

	RETURN_MSTR(ret);
}

/*
 * Opposite of $uhc().  Breaks down a complete nick!user@host
 * into smaller components, based upon absolute wildcards.
 * Eg, *!user@host becomes user@host.  And *!*@*.host becomes *.host
 * Based on the contribution and further changes by Peter V. Evans 
 * (arc@anet-chi.com)
 */
BUILT_IN_FUNCTION(function_deuhc, input)
{
	char	*buf;
 
	buf = LOCAL_COPY(input);
 
	if (!strchr(buf, '!') || !strchr(buf, '@'))
		RETURN_EMPTY;

	if (!strncmp(buf, "*!", 2))
	{
		buf += 2;
		if (!strncmp(buf, "*@", 2))
			buf += 2;
	}

	RETURN_STR(buf);
}


BUILT_IN_FUNCTION(function_ftime, words)
{
	char *	filename;
	Filename fullname;
	Stat 	s;

	GET_DWORD_ARG(filename, words);

	if (!filename || !*filename)
		filename = words, words = NULL;

	if (normalize_filename(filename, fullname))
		RETURN_EMPTY;

	if (stat(fullname, &s) == -1)
		RETURN_EMPTY;

	RETURN_INT(s.st_mtime);
}

BUILT_IN_FUNCTION(function_irclib, input)
{
	RETURN_STR(irc_lib);
}

BUILT_IN_FUNCTION(function_substr, input)
{
	char *srch;
	ssize_t span;

	GET_DWORD_ARG(srch, input);

	if ((span = stristr(input, srch)) >= 0)
		RETURN_INT((unsigned long) span);
	else
		RETURN_INT(-1);
}

BUILT_IN_FUNCTION(function_rsubstr, input)
{
	char *srch;
	ssize_t	span;

	GET_DWORD_ARG(srch, input);

	if ((span = rstristr(input, srch)) >= 0)
		RETURN_INT((unsigned long) span);
	else
		RETURN_INT(-1);
}

BUILT_IN_FUNCTION(function_nohighlight, input)
{
	char *outbuf, *ptr;

	ptr = outbuf = alloca(strlen(input) * 3 + 1);
	while (*input)
	{
		switch (*input)
		{
			case REV_TOG:
			case UND_TOG:
			case BOLD_TOG:
			case BLINK_TOG:
			case ALL_OFF:
			case ALT_TOG:
			case COLOR_TAG:
			case COLOR_EXTENDED_TAG:
			case '\033':	/* \033 is ESCape */
			{
				*ptr++ = REV_TOG;
				*ptr++ = (*input++ | 0x40);
				*ptr++ = REV_TOG;
				break;
			}
			default:
			{
				*ptr++ = *input++;
				break;
			}
		}
	}

	*ptr = 0;
	RETURN_STR(outbuf);
}

BUILT_IN_FUNCTION(function_isconnected, input)
{
	int refnum;

	/*
	 * Allow no arguments to reference from_server
	 */
	if (!*input)
		refnum = from_server;
	else
		GET_INT_ARG(refnum, input);

	if (refnum == -1)
		refnum = from_server;

	RETURN_INT(is_server_registered(refnum));
}

BUILT_IN_FUNCTION(function_currchans, input)
{
	int server = -1;
	int	win = 0;
	char *retval = NULL;
	const char *chan;

	if (input && *input)
		GET_INT_ARG(server, input)
	else
		server = -2;		/* DONT CHANGE THIS TO NOSERV */

	if (server == -1)
		server = from_server;

	while (traverse_all_windows2(&win))
	{
		if (server != -2 && get_window_server(win) != server)
			continue;
		if (!(chan = get_window_echannel(win)))
			continue;

		malloc_strcat_wordlist(&retval, space, "\"");
		malloc_strcat_wordlist(&retval, empty_string, ltoa(get_window_server(win)));
		malloc_strcat_wordlist(&retval, space, chan);
		malloc_strcat_wordlist(&retval, empty_string, "\"");
	}

	RETURN_MSTR(retval);
}

/*
 * Returns 1 if the specified function name is a built in function,
 * Returns 0 if not.
 */
BUILT_IN_FUNCTION(function_fnexist, input)
{
	char *fname;

	GET_FUNC_ARG(fname, input);
	RETURN_INT(func_exist(fname));
}

BUILT_IN_FUNCTION(function_cexist, input)
{
	char *fname;

	GET_FUNC_ARG(fname, input);
	RETURN_INT(command_exist(fname));
}


/*
 * These are used as an interface to regex support.  Here's the plan:
 *
 * $regcomp(<pattern>) 
 *	will return an $encode()d string that is suitable for
 * 		assigning to a variable.  The return value of this
 *		function must at some point be passed to $regfree()!
 *
 * $regexec(<compiled> <string>)
 *	Will return "0" or "1" depending on whether or not the given string
 *		was matched by the previously compiled string.  The value
 *		for <compiled> must be a value previously returned by $regex().
 *		Failure to do this will result in undefined chaos.
 *
 * $regerror(<compiled>)
 *	Will return the error string for why the previous $regexec() or 
 *		$regex() call failed.
 *
 * $regfree(<compiled>)
 *	Will free off any of the data that might be contained in <compiled>
 *		You MUST call $regfree() on any value that was previously
 *		returned by $regex(), or you will leak memory.  This is not
 *		my problem (tm).  It returns the FALSE value.
 */

static int last_regex_error = 0; 		/* XXX */

BUILT_IN_FUNCTION(function_regcomp_cs, input)
{
	char *	dest;
	regex_t preg;
	int	flag;

	flag = REG_EXTENDED;
#ifdef REG_ENHANCED
	flag |= REG_ENHANCED;
#endif

	memset(&preg, 0, sizeof(preg)); 	/* make valgrind happy */
	last_regex_error = regcomp(&preg, input, flag);

	dest = transform_string_dyn("+B85", (char *)&preg, 
					sizeof(regex_t), NULL);
	RETURN_MSTR(dest);
}

BUILT_IN_FUNCTION(function_regcomp, input)
{
	char *	dest;
	regex_t preg;
	int	flag;

	flag = REG_EXTENDED | REG_ICASE;
#ifdef REG_ENHANCED
	flag |= REG_ENHANCED;
#endif

	memset(&preg, 0, sizeof(preg)); 	/* make valgrind happy */
	last_regex_error = regcomp(&preg, input, flag);

	dest = transform_string_dyn("+B85", (char *)&preg, 
					sizeof(regex_t), NULL);
	RETURN_MSTR(dest);
}

/*
 * unsave_regex - Turn a $regcomp() return value back into a (regex_t)
 *
 * Returns 0 if 'unsaved' decoded into exactly one (regex_t), -1 otherwise.
 *
 * XXX - This is only a sanity check.  A (regex_t) contains pointers that
 * belong to libc, and anyone can forge a string of the right size.  The
 * real fix is to keep the (regex_t)s in a table and hand out refnums.
 */
static int     unsave_regex (const char *unsaved, regex_t *preg, const char *who)
{
	size_t  len;

	memset(preg, 0, sizeof(*preg));
	len = transform_string(B85_xform, XFORM_DECODE, NULL,
				unsaved, strlen(unsaved),
				(char *)preg, sizeof(*preg));
	if ((ssize_t)len < 0 || len != sizeof(*preg))
	{
		yell("First argument to $%s() is not a value from $regcomp()", who);
		memset(preg, 0, sizeof(*preg));
		return -1;
	}
	return 0;
}

BUILT_IN_FUNCTION(function_regexec, input)
{
	char *	unsaved;
	regex_t preg;

	GET_FUNC_ARG(unsaved, input);
	if (unsave_regex(unsaved, &preg, "regexec"))
		RETURN_EMPTY;
	last_regex_error = regexec(&preg, input, 0, NULL, 0);
	RETURN_INT(last_regex_error);	/* DONT PASS FUNC CALL TO RETURN_INT */
}

BUILT_IN_FUNCTION(function_regmatches, input)
{
	char *	unsaved;
	size_t	nmatch;
	char *	ret = NULL;
	regex_t preg;
	regmatch_t *pmatch = NULL;

	GET_FUNC_ARG(unsaved, input);
	GET_INT_ARG(nmatch, input);

	if (unsave_regex(unsaved, &preg, "regmatches"))
		RETURN_EMPTY;

	RESIZE(pmatch, regmatch_t, nmatch);
	if (!(last_regex_error = regexec(&preg, input, nmatch, pmatch, 0)))
	{
	    size_t	n;
	    const char *rm_so_str, *rm_eo_str;
	    int		rm_so_str_cnt, rm_eo_str_cnt;

	    for (n = 0; n < nmatch; n++) 
	    {
		if (pmatch[n].rm_so < 0)
		{
			/* This may need to be continue depending
			 * on the regex implementation */
			break;
		}
		rm_so_str = input + pmatch[n].rm_so;
		rm_eo_str = input + pmatch[n].rm_eo;
		rm_so_str_cnt = count_initial_codepoints(input, rm_so_str);
		rm_eo_str_cnt = count_initial_codepoints(input, rm_eo_str);

		malloc_strcat_word(&ret, space, ltoa(rm_so_str_cnt), DWORD_NO);
		malloc_strcat_word(&ret, space, ltoa(rm_eo_str_cnt - rm_so_str_cnt), DWORD_NO);
	    }
	}
	new_free((char **)&pmatch);
	RETURN_MSTR(ret);	/* DONT PASS FUNC CALL TO RETURN_INT */
}

BUILT_IN_FUNCTION(function_regerror, input)
{
	char *	unsaved;
	char *	error_buf;
	regex_t	preg;

	GET_FUNC_ARG(unsaved, input);

	if (unsave_regex(unsaved, &preg, "regerror"))
		RETURN_EMPTY;

	error_buf = alloca(1024);
	*error_buf = 0;
	if (last_regex_error)
		regerror(last_regex_error, &preg, error_buf, 1024);
	RETURN_FSTR(error_buf);
}

BUILT_IN_FUNCTION(function_regfree, input)
{
	char *unsaved;
	regex_t	preg;

	GET_FUNC_ARG(unsaved, input);
	if (unsave_regex(unsaved, &preg, "regfree"))
		RETURN_EMPTY;

	regfree(&preg);
	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_getenv, input)
{
	char *env;

	GET_FUNC_ARG(env, input);
	RETURN_STR(getenv(env));
}

BUILT_IN_FUNCTION(function_count, input)
{
	char 	*str;
	const char *str2;
	int 	count = 0;
	ssize_t	span;

	GET_DWORD_ARG(str, input);
	str2 = input;

	for (;;)
	{
		if ((span = stristr_bytes(str2, str)) < 0)
			break;

		count++;
		str2 += span + 1;
	}

	RETURN_INT(count);
}

/*
 * Usage: $randread(filename)
 * Returns: A psuedo-random line in the specified file
 * Based on work contributed by srfrog
 *
 * XXX This function is not encoding aware.
 * I'm not even sure if that's possible.
 */
BUILT_IN_FUNCTION(function_randread, input)
{
	FILE 	*fp;
	char *	buffer;
	char 	*filename;
	Filename fullname;
	off_t	filesize, offset;

	GET_DWORD_ARG(filename, input);

	if (normalize_filename(filename, fullname))
		RETURN_EMPTY;
	if ((filesize = file_size(fullname)) <= 0)
		RETURN_EMPTY;
	if ((fp = fopen(fullname, "r")) == NULL)
		RETURN_EMPTY;

	offset = random_number(0) % filesize - 1;
	fseeko(fp, offset, SEEK_SET);

	buffer = alloca(BIG_BUFFER_SIZE + 1);
	if (!fgets(buffer, BIG_BUFFER_SIZE, fp))
	{
		if (feof(fp))
		{
			/* 
			 * BTW, all this nonsense here and below is to satisfy clang,
			 * who is deeply concerned that rewind seek might fail and we
			 * aren't handling it.
			 */
			if (fseek(fp, (long)0, SEEK_SET))
			{
				strlcpy(buffer, "randread: something went really wrong (1a)", BIG_BUFFER_SIZE);
				goto randread_cleanup;
			}
		}
		else
		{
			strlcpy(buffer, "randread: something went really wrong (1b)", BIG_BUFFER_SIZE);
			goto randread_cleanup;
		}
	}
	if (!fgets(buffer, BIG_BUFFER_SIZE, fp))
	{
		if (feof(fp))
		{
			if (fseek(fp, (long)0, SEEK_SET))
			{
				strlcpy(buffer, "randread: something went really wrong (2)", BIG_BUFFER_SIZE);
				goto randread_cleanup;
			}
			if (!fgets(buffer, BIG_BUFFER_SIZE, fp))
			{
				strlcpy(buffer, "randread: something went really wrong (3)", BIG_BUFFER_SIZE);
				goto randread_cleanup;
			}
		}
		else
		{
			strlcpy(buffer, "randread: something went really wrong (4)", BIG_BUFFER_SIZE);
			goto randread_cleanup;
		}
	}

randread_cleanup:
	chomp(buffer);
	fclose(fp);

	RETURN_FSTR(buffer);
}

/* 
 * Search and replace function --
 * Usage:   $msar(c/search/replace/data)
 *  Commands:
 *              r - treat data as a variable name and
 *                  return the replaced data to the variable
 *              g - Replace all instances, not just the first one
 *              i - does a stristr()
 * The delimiter may be any character that is not a command (typically /)
 * The delimiter MUST be the first character after the command
 * Returns empty string on error
 *
 * Written by panasync, Contributed on 12/03/1997
 * Rewritten mostly from scratch, on Feb 14, 2005
 */
BUILT_IN_FUNCTION(function_msar, input)
{
	int	variable = 0, 
		global = 0, 
		case_sensitive = 0;
	int	delimiter;
	char *	last_segment;
	char *	text;
	char *	after;
	char *	workbuf = NULL;
	char *	search;
	char *	replace;
	size_t	cpoffset;
	char	*s, *p;
	char *	delimstr;
	ptrdiff_t	offset;

	/*
	 * Scan the leading part of the argument list, slurping up any
	 * options, and grabbing the delimiter character.  If we don't
	 * come across a delimiter, then just end abruptly.
	 */
	for (;; input++)
	{
		if (*input == 'r')
			variable = 1;
		else if (*input == 'g')
			global = 1;
		else if (*input == 'i')
			case_sensitive = 0;
		else if (*input == 'c')
			case_sensitive = 1;
		else if (!*input)
			RETURN_EMPTY;
		else
		{
			while ((delimiter = next_code_point2(input, &offset, 0)) == -1)
				input++;
			input += offset;
			break;
		}
	}

	delimstr = alloca(16);
	ucs_to_utf8(delimiter, (char *)delimstr, 16);

	/* Now that we have the delimiter, find out what we're substituting */
	if (!(last_segment = (char *)(intptr_t)rcpindex(input + strlen(input), input, (char *)delimstr, 1, &cpoffset)))
		RETURN_EMPTY;

	/* 
	 * The last segment is either a text string, or a variable.  If it
	 * is a variable, look up its value.
	 *
	 * XXX This two-step is required because the delimiter might be
	 * more than one byte.  So we null out the first byte, but move
	 * last segment to the first byte of the following CP.
	 */
	p = s = last_segment;
	next_code_point2(s, &offset, 1);
	s += offset;
	*p = 0;
	last_segment = s;

	if (variable == 1) 
		text = get_variable(last_segment);
	else
		text = malloc_strdup(last_segment);

	/*
	 * Perform substitutions while there are still pairs remaining.
	 */
	while (input && *input)
	{
	    /*
	     * "input" contains pairs of strings like:
	     *	search<delim>replace[<delim>|<eol>]
	     *
	     * If we don't find a pair, then perform no substitution --
	     * just bail out right here.
	     */
	    search = next_in_div_list(input, &after, delimiter);
	    if (!search || !*search)
		break;
	    replace = next_in_div_list(after, &after, delimiter);
/*
	    if (!replace || !*replace)
		break;
*/
	    input = after;

	    workbuf = substitute_string(text, search, replace, 
					case_sensitive, global);
	    new_free(&text);
	    text = workbuf;
	}

        if (variable) 
                add_var_alias(last_segment, text, 0);
	return text;
}

/*
 * Usage: $leftpc(COUNT TEXT)
 * Return the *longest* initial part of TEXT that includes COUNT + 1 printable
 * characters. (Don't ask)
 */
BUILT_IN_FUNCTION(function_leftpc, word)
{
	char ** 	prepared = NULL;
	char *		retval;
	int		my_lines = 1;
	int		count;

	GET_INT_ARG(count, word);
	if (count < 0 || !*word)
		RETURN_EMPTY;

	/* Convert the string to "attribute format" */
	word = new_normalize_string(word, 0, NORMALIZE);

	/* Count off the first line of stuff */
	prepared = prepare_display(-1, word, count, &my_lines, PREPARE_NOWRAP);

	/* Convert the first line back to "logical format" */
	retval = denormalize_string((char *)prepared[0]);

	/* Clean up and return. */
	new_free(&word);
	return retval;
}


/*
 * This was written to have the same net-effect as bx.  However, we use
 * ^C codes rather than ansi codes as bx does.  You shouldnt notice one
 * way or the other.
 */
char *	function_cparse (char *input)
{
	int 	i, j, max;
	char 	*output;
	int	noappend = 0, expand = 0;
	char *	stuff;

	if (*input == '"')
	{
		stuff = new_next_arg(input, &input);
		expand = 1;
	}
	else
		stuff = input;

	output = (char *)alloca(strlen(stuff) * 3 + 4);

	for (i = 0, j = 0, max = strlen(stuff); i < max; i++)
	{
		if (stuff[i] == '%' && stuff[i+1])
		{
		    i++;
		    switch (stuff[i])
		    {
			case 'k':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '0';
				break;
			case 'r':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '1';
				break;
			case 'g':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '2';
				break;
			case 'y':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '3';
				break;
			case 'b':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '4';
				break;
			case 'm':
			case 'p':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '5';
				break;
			case 'c':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '6';
				break;
			case 'w':
				output[j++] = COLOR_TAG;
				output[j++] = '3';
				output[j++] = '7';
				break;

			case 'K':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '0';
				break;
			case 'R':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '1';
				break;
			case 'G':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '2';
				break;
			case 'Y':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '3';
				break;
			case 'B':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '4';
				break;
			case 'M':
			case 'P':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '5';
				break;
			case 'C':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '6';
				break;
			case 'W':
				output[j++] = COLOR_TAG;
				output[j++] = '5';
				output[j++] = '7';
				break;

			case '0': case '1': case '2': case '3': 
			case '4': case '5': case '6': case '7':
				output[j++] = COLOR_TAG;
				output[j++] = ',';
				output[j++] = '4';
				output[j++] = stuff[i];
				break;

			case 'F':
				output[j++] = BLINK_TOG;
				break;
			case 'n':
				output[j++] = COLOR_TAG;
				output[j++] = '-';
				output[j++] = '1';
				output[j++] = ALL_OFF;
				break;
			case 'X':
				output[j++] = COLOR_EXTENDED_TAG;
				break;

			case 'N':
				noappend = 1;
				break;
			case '%':
				output[j++] = stuff[i];
				break;
			default:
				output[j++] = '%';
				output[j++] = stuff[i];
				break;
		    }
		}
		else
			output[j++] = stuff[i];
	}
	if (noappend == 0)
	{
		output[j++] = COLOR_TAG;
		output[j++] = '-';
		output[j++] = '1';
	}
	output[j] = 0;

	if (expand)
	{
		stuff = expand_alias(output, input);
		RETURN_MSTR(stuff);
	}

	RETURN_STR(output);
}

/*
 * $uname()
 * Returns system information.  Expandoes %a, %s, %r, %v, %m, and %n
 * correspond to uname(1)'s -asrvmn switches.  %% expands to a literal
 * '%'.  If no arguments are given, the function returns %s and %r (the
 * same information given in the client's ctcp version reply).
 *
 * Contributed by Matt Carothers (CrackBaby) on Dec 20, 1997
 */
BUILT_IN_FUNCTION(function_uname, input)
{
	struct utsname 	un;
	size_t		input_len;
	size_t		input_span;
	char *		output;
	size_t		output_span;

	if (uname(&un) == -1)
		RETURN_STR("unknown");

	if (!*input)
		input = LOCAL_COPY("%s %r");

	input_len = strlen(input);
	output = alloca(BIG_BUFFER_SIZE + 1);
	*output = 0;

	for (output_span = input_span = 0; input_span < input_len; input_span++)
	{
		if (output_span >= BIG_BUFFER_SIZE - 32)
			break;

		if (input[input_span] == '%') 
		{
		    input_span++;
		    switch (input[input_span]) 
		    {
#define PRESS_STRING(x)  snprintf(output+output_span, BIG_BUFFER_SIZE - output_span, "%s", x );

			case 'm':	
				PRESS_STRING(un.machine);
				break;
			case 'n':	
				PRESS_STRING(un.nodename);
				break;
			case 'r':	
				PRESS_STRING(un.release);
				break;
			case 's':	
				PRESS_STRING(un.sysname);
				break;
			case 'v':	
				PRESS_STRING(un.version);
				break;
			case 'a':	
				snprintf(output + output_span, 
					 BIG_BUFFER_SIZE - output_span,
					"%s %s %s %s %s",
					un.sysname, un.nodename,
					un.release, un.version,
					un.machine);
				break;
			case '%':	
				PRESS_STRING("%");
				break;
			default:
				output[output_span++] = '%';
				output[output_span++] = input[input_span];
				output[output_span] = 0;
				break;
		    }
		    output_span = strlen(output);
		}
		else
		    output[output_span++] = input[input_span];
	}
	output[output_span] = 0;

	RETURN_FSTR(output);
}

BUILT_IN_FUNCTION(function_querywin, args)
{
	int	w = 0;
	char *	nick = NULL;
	int	servref = -1;
	const char *q;

	GET_FUNC_ARG(nick, args);
	if (args && *args)
		GET_INT_ARG(servref, args);

	while (traverse_all_windows2(&w))
	{
	    q = get_window_equery(w);
	    if (q && !my_stricmp(q, nick))
		if (servref < 0 || servref == get_window_server(w))
			RETURN_INT(get_window_user_refnum(w));
	}

	RETURN_INT(-1);
}

/*
 * $mask(type address)      OR
 * $mask(address type)
 * Returns address with a mask specified by type.
 *
 * $mask(1 nick!khaled@mardam.demon.co.uk)  returns *!*khaled@mardam.demon.co.uk
 * $mask(2 nick!khaled@mardam.demon.co.uk)  returns *!*@mardam.demon.co.uk
 *
 * The available types are:
 *
 * 0: *!user@host.domain
 * 1: *!*user@host.domain
 * 2: *!*@host.domain
 * 3: *!*user@*.domain
 * 4: *!*@*.domain
 * 5: nick!user@host.domain
 * 6: nick!*user@host.domain
 * 7: nick!*@host.domain
 * 8: nick!*user@*.domain
 * 9: nick!*@*.domain
 * 10:*!*user@* 
 */
BUILT_IN_FUNCTION(function_mask, args)
{
	char **my_dot = NULL, **colon = NULL;
 	char *buff, *my_nickname, *my_username, *my_hostname, *dmask, *dbuff, *p, *fa;
	unsigned i, coloncount, dotcount, nondigit, method, userlen;
	int	size;

	fa = new_next_arg(args, &args);

	if (is_number(fa)) {
		method = my_atol(fa);
		my_nickname = args;
	} else {
		my_nickname = fa;
		GET_INT_ARG(method, args);
	}

	if ((p = strchr(my_nickname, '!'))) {
		*p++ = '\0';
		my_username = p;
	} else {
		p = my_nickname;
		my_nickname = LOCAL_COPY("*");
		my_username = p;
	}

	if ((p = strchr(p, '@'))) {
		*p++ = '\0';
		my_hostname = p;
		userlen = strlen(my_username);
	} else {
		RETURN_EMPTY;
	}

	buff = (char *) new_malloc(BIG_BUFFER_SIZE + 1);
	size = strlen(my_hostname) + 3;
	dbuff = (char *) new_malloc(size);
	p = dmask = dbuff + 1;
	strlcpy(p, my_hostname, size);

	for (i = coloncount = dotcount = nondigit = 0; p[i]; i++) {
		if (p[i] == '.') {
			if (!(dotcount % 50)) {
				new_realloc((void **) &my_dot,
					sizeof(char *) * (dotcount + 50));
			}

			my_dot[dotcount++] = p + i;
		} else if (p[i] == ':') {
			if (!(coloncount % 50)) {
				new_realloc((void **) &colon,
					sizeof(char *) * (coloncount + 50));
			}

			colon[coloncount++] = p + i;
		} else if (!isdigit(p[i])) {
			nondigit++;
		}
	}

	if (coloncount >= 2) {
		*(colon[1] + 1) = '*';
		*(colon[1] + 2) = '\0';
	} else if (!nondigit && dotcount == 3) {
		*(my_dot[2] + 1) = '*';
		*(my_dot[2] + 2) = '\0';
	} else if (dotcount >=2) {
		/* Treat domains like '.co.uk' as a tld. */

		if ((p + i - my_dot[dotcount - 2]) < 7) {
			if (dotcount >= 3) {
				dmask = my_dot[dotcount - 3] - 1;
				*dmask = '*';
			}
		} else {
			dmask = my_dot[dotcount - 2] - 1;
			*dmask = '*';
		}
	}

	switch (method) {
		case 0:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!%s@%s", my_username,
				my_hostname);
			break;
		case 1:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!*%s@%s",
				userlen > 7 ? my_username + 1 : my_username,
				my_hostname);
			break;
		case 2:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!*@%s",
				my_hostname);
			break;
		case 3:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!*%s@%s",
				userlen > 7 ? my_username + 1 : my_username, dmask);
			break;
		case 4:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!*@%s", dmask);
			break;
		case 5:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "%s!%s@%s",
				my_nickname, my_username, my_hostname);
			break;
		case 6:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "%s!*%s@%s",
				my_nickname, userlen > 7 ? my_username + 1 : my_username,
				my_hostname);
			break;
		case 7:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "%s!*@%s", my_nickname,
				my_hostname);
			break;
		case 8:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "%s!*%s@%s",
				my_nickname, userlen > 7 ? my_username + 1 : my_username,
				dmask);
			break;
		case 9:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "%s!*@%s", my_nickname,
				dmask);
			break;
		case 10:
			snprintf(buff, BIG_BUFFER_SIZE + 1, "*!*%s@*", my_username);
			break;
		default:
			new_free(&buff);
			new_free(&dbuff);
			new_free(&my_dot);
			new_free(&colon);

			RETURN_EMPTY;
	}

	new_free(&dbuff);
	new_free(&my_dot);
	new_free(&colon);

	RETURN_MSTR(buff);
}

BUILT_IN_FUNCTION(function_ischanvoice, input)
{
	char	*nick;

	GET_FUNC_ARG(nick, input);
	RETURN_INT(is_chanvoice(input, nick));
}

BUILT_IN_FUNCTION(function_ishalfop, input)
{
	char	*nick;

	GET_FUNC_ARG(nick, input);
	RETURN_INT(is_halfop(input, nick));
}

BUILT_IN_FUNCTION(function_servports, input)
{
	int	servnum = from_server;

	if (*input)
		GET_INT_ARG(servnum, input);

	if (servnum == -1)
		servnum = from_server;
	if (servnum < 0 || servnum > server_list_size())
		RETURN_EMPTY;

	return malloc_sprintf(NULL, "%d %d", get_server_port(servnum),
				  get_server_local_port(servnum));
}

BUILT_IN_FUNCTION(function_chop, input)
{
	char *buffer;
	int howmany = 1;

	if (my_atol(input))
		GET_INT_ARG(howmany, input);

	buffer = malloc_strdup(input);
	chop(buffer, howmany);
	return buffer;
}

BUILT_IN_FUNCTION(function_getuid, input)
{
	RETURN_INT(getuid());
}

BUILT_IN_FUNCTION(function_getgid, input)
{
	RETURN_INT(getgid());
}

BUILT_IN_FUNCTION(function_getlogin, input)
{
	char *	login_name;

	login_name = alloca(256);
	if (getlogin_r(login_name, 256))
		RETURN_EMPTY;
	RETURN_FSTR(login_name);
}

BUILT_IN_FUNCTION(function_getpgrp, input)
{
	RETURN_INT(getpgrp());
}

BUILT_IN_FUNCTION(function_iscurchan, input)
{
	int	window = 0;
const 	char *	chan;
	char *	arg;

	GET_FUNC_ARG(arg, input);
	while (traverse_all_windows2(&window))
	{
		/*
		 * Check to see if the channel specified is the current
		 * channel on *any* window for the current server.
		 */
		if ((chan = get_window_echannel(window)) &&
				!my_stricmp(arg, chan) && 
				get_window_server(window) == from_server)
			RETURN_INT(1);
	}

	RETURN_INT(0);
}

/* <horny> can you add something for me?  */
BUILT_IN_FUNCTION(function_channel, input)
{
	char *chan;

	chan = next_func_arg(input, &input);	/* dont use GET_FUNC_ARG */
	return scan_channel(chan);
}

BUILT_IN_FUNCTION(function_pad, input)
{
	int	width;
	char	*pads;
	char	*retval;
	int	codepoint;
	int	j;
	ptrdiff_t	offset;

	GET_INT_ARG(width, input);
	GET_DWORD_ARG(pads, input);

	if ((codepoint = next_code_point2(pads, &offset, 0)) == -1)
		codepoint = ' ';	/* Sigh */

        if (width < 0)
	{
		width = -width;
		j = 1;
	}
	else if (width > 0)
		j = -1;
	else
		j = 0;

	retval = fix_string_width(input, j, codepoint, width, 0);
	RETURN_MSTR(retval);
}


/*
 * $remws(word word word / word word word)
 * Returns the right hand side unchanged, except that any word on the right
 * hand side that is also found on the left hand side will be removed.
 * Space is *not* retained.  So there.
 */
BUILT_IN_FUNCTION(function_remws, word)
{
	char    *left = NULL,
		*right = NULL,
		*retval = NULL;
	char	**lhs = NULL,
		**rhs = NULL;
	int	leftc,
		rightc,
		righti;

	left = word;
	if (!(right = strchr(word,'/')))
		RETURN_EMPTY;

	*right++ = 0;
	leftc = split_wordlist(left, &lhs, DWORD_DWORDS);
	if (leftc > 0)
		qsort((void *)lhs, leftc, sizeof(char *), sort_it);
	rightc = split_wordlist(right, &rhs, DWORD_DWORDS);

	for (righti = 0; righti < rightc; righti++)
	{
		if (leftc <= 0 || !bsearch(&rhs[righti], lhs, leftc, sizeof(char *), sort_it))
			malloc_strcat_word(&retval, space, rhs[righti], DWORD_DWORDS);
	}

	new_free((char **)&lhs);
	new_free((char **)&rhs);

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_printlen, input)
{
	char *copy;
	int	retval;

	copy = new_normalize_string(input, 2, NORMALIZE);
	retval = output_with_count(copy, 0, 0);
	new_free(&copy);
	RETURN_INT(retval);
}

BUILT_IN_FUNCTION(function_stripansicodes, input)
{
	char *retval;

        retval = new_normalize_string(input, 1, NORMALIZE);
	return retval;
}

/*
 * $isnumber(number base)
 * returns the empty value if nothing is passed to it
 * returns 0 if the value passed is not a number
 * returns 1 if the value passed is a number.
 *
 * The "base" number is optional and should be prefixed by the 
 * 	character 'b'.  ala,   $isnumber(0x0F b16) for hexadecimal.
 *	the special base zero (b0) means to 'auto-detect'.  Base must
 *	be between 0 and 36, inclusive.  If not, it defaults to 0.
 */
BUILT_IN_FUNCTION(function_isnumber, input)
{
	int	base = 0;
	char	*endptr;
	char	*barg;
	char	*number = NULL;
	int	segments = 0;

	/*
	 * See if the first arg is the base
	 */
	barg = next_arg(input, &input);

	/*
	 * If it is, the number is the 2nd arg
	 */
	if (barg && *barg == 'b' && is_number(barg + 1))
	{
		GET_FUNC_ARG(number, input);
	}
	/*
	 * Otherwise, the first arg is the number,
	 * the 2nd arg probably is the base
	 */
	else
	{
		number = barg;
		barg = next_arg(input, &input);
	}

	/*
	 * If the user specified a base, parse it.
	 * Must be between 0 and 36.
	 */
	if (barg && *barg == 'b')
	{
		base = my_atol(barg + 1);
		if (base < 0 || base > 36)
			base = 0;
	}

	/*
	 * Must have specified a number, though.
	 */
	RETURN_IF_EMPTY(number);

	/* XXX Why doesn't this use strtoimax? */
	strtol(number, &endptr, base);
	/* 
	 * You don't have to remind me that endptr can't be null
	 * here.  This is just to make clang be quiet 
	 */
	if (!endptr)
		RETURN_INT(0);

	if (endptr > number)
		segments++;
	if (*endptr == '.')
	{
		if (base == 0)
			base = 10;	/* XXX So i'm chicken. */
		number = endptr + 1;
		/* XXX Why doesn't this use strtoimax? */
		strtol(number, &endptr, base);
		if (endptr > number)
			segments++;
	}

	if (*endptr || segments == 0)
		RETURN_INT(0);
	else
		RETURN_INT(1);
}

/*
 * $rest(index string)
 * 	Returns 'string' starting at the 'index'th character
 * $rest(string)
 * 	Returns 'string' without the first character.
 * Just like $restw() does for words.
 * Technically, 'index' can be negative, but this isn't documented.
 */
BUILT_IN_FUNCTION(function_rest, input)
{
	int	start = 1;
	char *	test_input;
	int	len;
	char *	x;
	ptrdiff_t	offset;

	/*
	 * XXX - The 'index' argument should not be optional.
	 * So we have to determine if the 1st word is a number.
	 */
	test_input = input;
	parse_number(&test_input);
	if (test_input > input && my_isspace(*test_input))
		GET_INT_ARG(start, input);

	len = quick_code_point_count(input);

	if (start >= len || -start >= len)
		RETURN_EMPTY;
	else if (start >= 0)
	{
		/* Skip 'start' code points at the start */
		x = input;
		while (start-- > 0)
		{
			next_code_point2(x, &offset, 1);
			x += offset;
		}
		RETURN_STR(x);
	}
	else
	{
		/* Walk 'start' code points from the end */
		x = input + strlen(input);
		while (start++ < 0)
		{
			previous_code_point2(input, x, &offset);
			x += offset;
		}
		RETURN_STR(x);
	}
}


/* Written by panasync */
/* Re-written by CE */
#define GET_UNIFIED_ARRAY_FUNCTION(thisfn, nextfn)	\
BUILT_IN_FUNCTION( thisfn , input)			\
{							\
	char *s = NULL;					\
	char *r;					\
	char *ret = NULL;				\
	char **subresults;			\
	int	howmany = 0;				\
							\
	if (!input || !*input)					\
	{							\
		subresults = nextfn ("*", &howmany, 0, 0, 0);	\
		ret = unsplitw(&subresults, howmany, DWORD_DWORDS);	\
		RETURN_MSTR(ret);				\
	}							\
								\
	while ((s = next_arg(input, &input)))			\
	{							\
		subresults = nextfn (s, &howmany, 0, 0, 0);		\
		r = unsplitw(&subresults, howmany, DWORD_DWORDS);	\
		malloc_strcat_wordlist(&ret, space, r);	\
		new_free(&r);					\
	}							\
								\
	RETURN_MSTR(ret);					\
}

GET_UNIFIED_ARRAY_FUNCTION(function_getsets, pmatch_builtin_variables)
GET_UNIFIED_ARRAY_FUNCTION(function_getcommands, pmatch_builtin_commands)
GET_UNIFIED_ARRAY_FUNCTION(function_getfunctions, pmatch_builtin_functions)

/*
 * XXX This should be an alias.
 */
BUILT_IN_FUNCTION(function_stripc, input)
{
	char	*output;

	output = new_normalize_string(input, 1, STRIP_COLOR);
	RETURN_MSTR(output);
}

BUILT_IN_FUNCTION(function_stripcrap, input)
{
	char	*how;
	int	mangle;
	char	*output;

	GET_FUNC_ARG(how, input);
	mangle = parse_mangle(how, 0, NULL);

	output = new_normalize_string(input, 1, mangle);
	RETURN_MSTR(output);
}

/*
 * Date: Wed, 2 Sep 1998 18:20:34 -0500 (CDT)
 * From: CrackBaby <crack@feeding.frenzy.com>
 */
/* 
 * $getopt(<optopt var> <optarg var> <opt string> <argument list>)
 *
 * Processes a list of switches and args.  Returns one switch char each time
 * it's called, sets $<optopt var> to the char, and sets $<optarg var> to the
 * value of the next argument if the switch needs one.
 *
 * Syntax for <opt string> and <argument list> should be identical to
 * getopt(3).  A ':' in <opt string> is a required argument, and a "::" is an
 * optional one.  A '-' by itself in <argument list> is a null argument, and
 * switch parsing stops after a "--"
 *
 * If a switch requires an argument, but the argument is missing, $getopt()
 * returns a '-'  If a switch is given which isn't in the opt string, the
 * function returns a '!'  $<optopt var> is still set in both cases.
 *
 * Example usage:
 * while (option = getopt(optopt optarg "ab:c:" $*)) {
 *	switch ($option) {
 * 		(a) {echo * option "$optopt" used}
 * 		(b) {echo * option "$optopt" used - $optarg}
 * 		(c) {echo * option "$optopt" used - $optarg}
 * 		(!) {echo * option "$optopt" is an invalid option}
 * 		(-) {echo * option "$optopt" is missing an argument}
 *	}
 * }
 */
BUILT_IN_FUNCTION(function_getopt, input)
{
static	char	*switches = NULL,
		*args = NULL,
		*last_input = NULL,
		*swptr = NULL,
		*aptr = NULL;
static	size_t	input_size = 0;
	char	*optopt_var, 
		*optarg_var,
		*optstr,
		*optptr;
	char	*extra_args = NULL;
	int	arg_flag = 0;
	int	new_input = 0;
	char *	tmpstr;

	tmpstr = alloca(2);

	/* 
	 * If this is not the same argument set as last time, re-initialize
	 * the state variables to the new input data.
	 */
	if (last_input == NULL || strcmp(last_input, input)) 
	{
		input_size = strlen(input);
		malloc_strcpy(&last_input, input);

		new_realloc((void **)&switches, input_size * 2 + 1);
		*switches = 0;
		swptr = switches;

		new_realloc((void **)&args, input_size + 1);
		*args = 0;
		aptr = args;

		extra_args = (char *)alloca(input_size * 2 + 1);
		*extra_args = 0;

		new_input = 1;
	}

	/* Three arguments are required -- two variables and an op-string */
	GET_FUNC_ARG(optopt_var, input); 
	GET_FUNC_ARG(optarg_var, input); 
	GET_DWORD_ARG(optstr, input);
	if (!optopt_var || !optarg_var || !optstr)
		RETURN_EMPTY;

	if (new_input)
	{
	    char *	tmp;

	    /* Process each word in the input string */
	    while ((tmp = new_next_arg(input, &input)))
	    {
		/* Word is a switch or a group of switches */
		if (tmp[0] == '-' && 
		    tmp[1] && tmp[1] != '-' &&
		    arg_flag == 0)
		{
		    /* Look at each char after the '-' */
		    for (++tmp; *tmp; tmp++)
		    {
			/* 
			 * If the char is found in optstr and doesn't need 
			 * an argument, it's added to the switches list.
		   	 * switches are stored as "xy" where x is the switch 
			 * letter and y is:
			 *	'_' normal switch
			 *	':' switch with arg
			 *	'-' switch with missing arg
			 *	'!' unrecognized switch
			 */
			*swptr++ = *tmp;

			/* char is a valid switch */
			if ((optptr = strchr(optstr, *tmp)))
			{
			    /* char requires an argument */
			    if (optptr[1] == ':')
			    {
				/* -xfoo, argument is "foo" */
				if (tmp[1])
				{
					tmp++;
					strlcat(args, tmp, input_size + 1);
					strlcat(args, " ", input_size + 1);
					*swptr++ = ':';
					break;
				}
				/* 
				 * Otherwise note that the next word in 
				 * the input is our arg. 
				 */
				else if (*(optptr + 2) == ':')
					arg_flag = 2;
				else
					arg_flag = 1;
			    }
			    /* Switch needs no argument */
			    else 
				*swptr++ = '_';
			}
			/* Switch is not recognized */
			else 
			    *swptr++ = '!';
		    }
		}
		else
		{
		    /* Everything after a "--" is added to extra_args */
		    if (*tmp == '-' && tmp[1] == '-')
		    {
			tmp += 2;
			strlcat(extra_args, tmp, input_size * 2 + 1);
			strlcat(extra_args, input, input_size * 2 + 1);
			*input = 0;
		    }

		    /* A '-' by itself is a null arg  */
		    else if (*tmp == '-' && !*(tmp + 1))
		    {
			if (arg_flag == 1)
				*swptr++ = '-';
			else if (arg_flag == 2)
				*swptr++ = '_';
			*tmp = 0;
			arg_flag = 0;
		    }

		    /* 
		     * If the word doesn't start with a '-,' it must be
		     * either the argument of a switch or just extra info. 
		     */
		    else if (arg_flag)
		    {
			/* 
			 * If arg_flag is positive, we've processes
			 * a switch which requires an arg and we can
			 * just tack the word onto the end of args[] 
			 */
			strlcat(args, tmp, input_size + 1);
			strlcat(args, " ", input_size + 1);
			*swptr++ = ':';
			arg_flag = 0;
		    }
		    else
		    {
			/* 
			 * If not, we'll put it aside and add it to
			 * args[] after all the switches have been
			 * looked at. 
			 */
			strlcat(extra_args, tmp, input_size * 2 + 1);
			strlcat(extra_args, " ", input_size * 2 + 1);
		    }
		}
	    }

	    /* 
	     * If we're expecting an argument to a switch, but we've
	     * reached the end of our input, the switch is missing its
	     * arg. 
	     */
	    if (arg_flag == 1)
		*swptr++ = '-';
	    else if (arg_flag == 2)
		*swptr++ = '_';
	    strlcat(args, extra_args, input_size);

	    *swptr = 0;
	    swptr = switches;
	}

	/* Terminating condition */
	if (*swptr == 0)
	{
		add_var_alias(optopt_var, NULL, 0);
		add_var_alias(optarg_var, aptr, 0);

		*switches = 0;
		*args = 0;
		swptr = switches;
		aptr = args;
		new_free(&last_input);		/* Reset the system */

		RETURN_EMPTY;
	}

	tmpstr[0] = *swptr++;
	tmpstr[1] = 0;

	switch (*swptr++)
	{
		case '_':	
			add_var_alias(optopt_var, tmpstr, 0);
			add_var_alias(optarg_var, NULL, 0);
			RETURN_FSTR(tmpstr);
		case ':':
			add_var_alias(optopt_var, tmpstr, 0);
			add_var_alias(optarg_var, next_arg(aptr, &aptr), 0);
			/* add_var_alias(optarg_var, args, 0); */
			RETURN_FSTR(tmpstr);
		case '-':
			add_var_alias(optopt_var, tmpstr, 0);
			add_var_alias(optarg_var, NULL, 0);
			RETURN_FSTR("-");
		case '!':
			add_var_alias(optopt_var, tmpstr, 0);
			add_var_alias(optarg_var, NULL, 0);
			RETURN_FSTR("!");
		default:
			/* This shouldn't happen */
			yell("*** getopt switch broken: %s", tmpstr);
			RETURN_EMPTY;
	}
}

BUILT_IN_FUNCTION(function_isaway, input)
{
        int     refnum = -1;

        if (!*input)
                refnum = from_server;
        else
                GET_INT_ARG(refnum, input);

        if (get_server_away_message(refnum))
                RETURN_INT(1);

        RETURN_INT(0);
}


/* 
 * KnghtBrd requested this. Returns the length of the longest word
 * in the word list.
 */
BUILT_IN_FUNCTION(function_maxlen, input)
{
	size_t	maxlen = 0;
	size_t	len;
	char	*arg;

	while (input && *input)
	{
		GET_FUNC_ARG(arg, input)

		if ((len = quick_code_point_count(arg)) > maxlen)
			maxlen = len;
	}

	RETURN_INT(maxlen);
}


/*
 * KnghtBrd requested this.  It returns a string that is the leading
 * substring of ALL the words in the word list.   If no string is common
 * to all words in the word list, then the FALSE value is returned.
 *
 * I didn't give this a whole lot of thought about the optimal way to
 * do this, so if you have a better idea, let me know.  All i do here is
 * start at 1 character and walk my way longer and longer until i find a 
 * length that is not common, and then i stop there.  So the expense of this
 * algorithm is (M*N) where M is the number of words and N is the number of
 * characters they have in common when we're all done.
 */
BUILT_IN_FUNCTION(function_prefix, input)
{
	char	**words = NULL;
	int	numwords;
	int	max_len;
	int	len_index;
	int	word_index;
	char	*retval = NULL;

	RETURN_IF_EMPTY(input);

	numwords = split_wordlist(input, &words, DWORD_DWORDS);
	if (numwords == 0)
		RETURN_EMPTY;		/* "Oh bother," said pooh. */

	/* XXX Shouldn't this be a quick_code_point_count? */
	max_len = strlen(words[0]);

	for (len_index = 1; len_index <= max_len; len_index++)
	{
	    for (word_index = 1; word_index < numwords; word_index++)
	    {
		/*
		 * Basically, our stopping point is the first time we 
		 * see a string that does NOT share the first "len_index"
		 * characters with words[0] (which is chosen arbitrarily).
		 * As long as all words start with the same leading chars,
		 * we march along trying longer and longer substrings,
		 * until one of them doesnt work, and then we exit right
		 * there.
		 */
		/* -- note -- my_strnicmp() is utf8 aware */
		if (my_strnicmp(words[0], words[word_index], len_index))
		{
			/* so this needs to be utf-8 aware */
			const char *	q;
			int		n;
			ptrdiff_t	off;
			size_t		bytes;

			q = words[0];
			for (n = 0; n < len_index - 1 && *q; n++)
			{
				if (next_code_point2(q, &off, 1) <= 0)
					break;
				q += off;
			}
			bytes = (size_t)(q - words[0]);
			retval = new_malloc(bytes + 1);
			strlcpy(retval, words[0], bytes + 1);
			new_free((char **)&words);
			return retval;
		}
	    }
	}

	malloc_strcat_word(&retval, space, words[0], DWORD_DWORDS);
	new_free((char **)&words);
	RETURN_MSTR(retval);
}

/*
 * I added this so |rain| would stop asking me for it. ;-)  I reserve the
 * right to change the implementation of this in the future. 
 */
BUILT_IN_FUNCTION(function_functioncall, input)
{
	/*
	 * These two variables are supposed to be private inside alias.c
	 * Even though i export them here, it is EVIL EVIL EVIL to use
	 * them outside of alias.c.  So do not follow my example and extern
	 * these for your own use -- because who knows, one day i may make
	 * them static and your use of them will not be my fault! :p
	 */
#if 0
	extern	int	wind_index;		 	/* XXXXX Ick */
	extern	int	last_function_call_level;	/* XXXXX Ick */
#endif

	/*
	 * If the last place we slapped down a FUNCTION_RETURN is in the
	 * current operating stack frame, then we're in a user-function
	 * call.  Otherwise we're not.  Pretty simple.
	 */
	if (last_function_call_level == wind_index)
		RETURN_INT(1);
	else
		RETURN_INT(0);
}

/*
 * Creates a 32 bit hash value for a specified string
 * Usage: $hash_32bit(word length)
 *
 * "word" is the value to be hashed, and "length" is the number
 * of characters to hash.  If "length" is omitted or not 0 < length <= 64,
 * then it defaults to 20.
 *
 * This was contributed by srfrog (srfrog@lice.com).  I make no claims about
 * the usefulness of this hashing algorithm.
 *
 * The name was chosen just in case we decided to implement other hashing
 * algorithms for different sizes or types of return values.
 */
BUILT_IN_FUNCTION(function_hash_32bit, input)
{
	char *		u_word;
	char *		word;
	char		c;
	unsigned	bit_hi = 0;
	int		bit_low = 0;
	int		h_val;
	int		len;

	word = new_next_arg(input, &input);
	len = my_atol(nonull(new_next_arg(input, &input)));
	if (!word || !*word)
		word = input;

	if (len <= 0 || len > 64)
		len = 20;

	for (u_word = word; *u_word && len > 0; ++u_word, --len)
	{
		c = tolower(*u_word);
		bit_hi = (bit_hi << 1) + c;
		bit_low = (bit_low >> 1) + c;
	}
	h_val = ((bit_hi & 8191) << 3) + (bit_low & 0x7);
	RETURN_INT(h_val);
}


/*
 * Usage: $indextoword(position text)
 *
 * This function returns the word-number (counting from 0) that contains
 * the 'position'th character in 'text' (counting from 0), such that the
 * following expression:
 *
 *		$word($indextoword($index(. $*) $*) $*)
 *
 * would return the *entire word* in which the first '.' in $* is found.
 * If 'position' is -1, or past the end of the string, -1 is returned as
 * an error flag.  Note that this function can be used anywhere that a
 * word-number would be used, such as $chngw().  The empty value is returned
 * if a syntax error returns.
 *
 * DONT ASK ME to support 'position' less than 0 to indicate a position
 * from the end of the string.  Either that can be supported, or you can 
 * directly use $index() as the first argument; you can't do both.  I chose
 * the latter intentionally.  If you really want to calculate from the end of
 * your string, then just add your negative value to $strlen(string) and
 * pass that.
 *
 * 10/01/02 At the suggestion of fudd and rain, if pos == len, then return
 * the number of words in 'input' because if the cursor is at the end of the
 * input prompt and you do $indextoword($curpos() $L), right now it would
 * return EMPTY but it should return the word number right before the cursor.
 */
BUILT_IN_FUNCTION(function_indextoword, input)
{
	char *s;
	int	pos, count;
	int	i;
	ptrdiff_t	offset;

	GET_INT_ARG(pos, input);
	count = quick_code_point_count(input);
	if (pos < 0 || pos > count)
		RETURN_EMPTY;

	s = input;
	for (i = 0; i < pos; i++)
	{
		next_code_point2(s, &offset, 1);
		s += offset;
	}

	/*
	 * This is a special case to handle multiple runs of words.
	 * According to our legacy word rules, the *FIRST* space after
	 * a word belongs to the previous word; but the second and
	 * subsequent spaces belong to the following word. (urgh).
	 *
	 * In order to "fake" this, we put a non-space character right
	 * here to make it "count" as a word if it isn't the first one.
	 * But naturally, we only do that if we're not at the eos.
	 */
	if (*s)
	{
		*s = 'x';
		*++s = 0;
	}

	RETURN_INT(count_words(input, DWORD_DWORDS, "\"") - 1);
}

BUILT_IN_FUNCTION(function_realpath, input)
{
	Filename	resolvedname;

	if (!normalize_filename(input, resolvedname))
		RETURN_FSTR(resolvedname);

	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_ttyname, input)
{
	Filename	t;

	*t = 0;
	if (ttyname_r(0, t, sizeof(t)))
		RETURN_EMPTY;
	RETURN_FSTR(t);
}

/* 
 * $insert(num word string of text)
 * returns "string of text" such that "word" begins in the "num"th position
 * in the string ($index()-wise)
 * NOTE: Positions are numbered from 0
 * EX: $insert(3 baz foobar booya) returns "foobazbarbooya"
 */
BUILT_IN_FUNCTION(function_insert, input)
{
	char 	*s;
	char 	*first_part, *second_part, *extra;
	int	where;
	char	*retval;
	ptrdiff_t	offset;

	GET_INT_ARG(where, input);
	GET_DWORD_ARG(extra, input);

	first_part = input;
	s = input;
	for (;;)
	{
		if (where <= 0)
			break;
		if (!*s)
			break;

		while (next_code_point2(s, &offset, 0) == -1)
			s++;
		s += offset;
		where--;
	}

	second_part = LOCAL_COPY((char *)s);
	*s = 0;

	retval = malloc_strdup3(first_part, extra, second_part);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_stat, words)
{
	Filename expanded;
	char *	filename;
	char *	retval = NULL;
	Stat	sb;

	if (!(filename = new_next_arg(words, &words)))
		filename = words;

	if (!filename || !*filename)
		RETURN_INT(-1);

	if (normalize_filename(filename, expanded))
		RETURN_INT(-1);

	if (stat(expanded, &sb) < 0)
		RETURN_EMPTY;

	malloc_sprintf(&retval,
		"%d %d %o %d %d %d %d "
		UINTMAX_FORMAT" "UINTMAX_FORMAT" "UINTMAX_FORMAT" "
		INTMAX_FORMAT" "INTMAX_FORMAT" "INTMAX_FORMAT,
		(int)	sb.st_dev,		/* device number */
		(int)	sb.st_ino,		/* Inode number */
		(int)	sb.st_mode,		/* Permissions */
		(int)	sb.st_nlink,		/* Hard links */
		(int)	sb.st_uid,		/* Owner UID */
		(int)	sb.st_gid,		/* Owner GID */
		(int)	sb.st_rdev,		/* Device type */
		(uintmax_t)sb.st_size,		/* Size of file */
		(uintmax_t)sb.st_blksize,	/* Size of each block */
		(uintmax_t)sb.st_blocks,	/* Blocks used in file */
		(intmax_t)sb.st_atime,		/* Last-access time */
		(intmax_t)sb.st_mtime,		/* Last-modified time */
		(intmax_t)sb.st_ctime		/* Last-change time */
			);

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_isdisplaying, input)
{
	RETURN_INT(get_window_display());
}

BUILT_IN_FUNCTION(function_getcap, input)
{
	char *	type;

	GET_FUNC_ARG(type, input);
	if (!my_stricmp(type, "TERM"))
	{
		const char *	retval;
		char *	term = NULL;
		int	querytype = 0;
		int	mangle = 1;
		
		GET_FUNC_ARG(term, input);
		if (*input)
			GET_INT_ARG(querytype, input);
		if (*input)
			GET_INT_ARG(mangle, input);

		if (!term)			/* This seems spurious */
			RETURN_EMPTY;
		
		if ((retval = get_term_capability(term, querytype, mangle)))
			RETURN_STR(retval);

		RETURN_EMPTY;
	}

	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_getset, input)
{
	char *retval = make_string_var(input);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_builtin, input)
{
	char *(*efunc) (void) = NULL;
	IrcVariable *sfunc;

	get_var_alias(input, &efunc, &sfunc);
	if (efunc == NULL)
		RETURN_EMPTY;
	return efunc();
}

/*
 * Returns what the status-line %F expando would return, except it is 
 * space-seperated.  Basically, it is all the windows that are invisible
 * that have /window notify on, and have output while they were invisible.
 */
BUILT_IN_FUNCTION(function_notifywindows, input)
{
	char *	retval = NULL;
	int	window = 0;

	while (traverse_all_windows2(&window))
		if (get_window_notified(window))
			malloc_strcat_word(&retval, space, ltoa(get_window_user_refnum(window)), DWORD_NO);

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_loadinfo, input)
{
	return malloc_sprintf(NULL, "%d %s %s %s" , current_line(), current_filename()
			, current_loader(), current_package() ? current_package() : empty_string);
}

BUILT_IN_FUNCTION(function_wordtoindex, input)
{
	int		wordnum;
	const char *	ptr;
	int		cpidx;

	GET_INT_ARG(wordnum, input);
	real_move_to_abs_word(input, &ptr, wordnum, DWORD_DWORDS, "\"");
	cpidx = quick_code_point_index(input, ptr);
	RETURN_INT(cpidx);
}

/*
 * These four functions contributed by 
 * B. Thomas Frazier (tfrazier@mjolnir.gisystems.net)
 * On December 12, 2000.
 */

BUILT_IN_FUNCTION(function_iptolong, word)
{
	char *  	dotted_quad;
	SSu		ssu;

	GET_FUNC_ARG(dotted_quad, word);

	memset(&ssu, 0, sizeof(ssu));
	ssu.si.sin_family = AF_INET;
	if ((paddr_to_ssu(dotted_quad, &ssu, 0)))
		RETURN_EMPTY;
	return malloc_sprintf(NULL, "%lu", (unsigned long)ntohl(ssu.si.sin_addr.s_addr));
}

BUILT_IN_FUNCTION(function_longtoip, word)
{
	char *  ip32;
	SSu 	ssu;
	char *	host;

	GET_FUNC_ARG(ip32, word);

	host = alloca(256);
	memset(&ssu, 0, sizeof(ssu));
	ssu.si.sin_family = AF_INET;
	ssu.si.sin_addr.s_addr = (unsigned long)ntohl(strtoul(ip32, NULL, 10));
	if ((ssu_to_paddr(&ssu, host, 256, NULL, 0, NI_NUMERICHOST)))
		RETURN_EMPTY;

	RETURN_FSTR(host);
}

BUILT_IN_FUNCTION(function_isencrypted, input)
{
	int	sval = from_server;

	if (*input)
		GET_INT_ARG(sval, input);

	/* garbage in, garbage out. */
	if (sval < 0 || sval >= server_list_size())
		RETURN_INT(0);

	/* Check if it is encrypted connection */
	RETURN_INT(get_server_ssl_enabled(sval));
}

BUILT_IN_FUNCTION(function_ssl, words)
{
	RETURN_INT(client_ssl_enabled());
}

BUILT_IN_FUNCTION(function_cipher, input)
{
	int     	sval = from_server;
	const char *	ret;

	if (*input)
		GET_INT_ARG(sval, input);

	if (sval < 0 || sval >= server_list_size())
		RETURN_EMPTY;

	ret = get_server_ssl_cipher(sval);
	RETURN_STR(ret);
}

#define MATH_RETVAL(x)						\
	{							\
		if (errno == 0) 				\
			RETURN_FLOAT(x);			\
		else if (errno == EDOM) 			\
			RETURN_STR("DOM");			\
		else if (errno == ERANGE) 			\
			RETURN_STR("RANGE");			\
		else						\
			RETURN_EMPTY;				\
	}

#define MATH_FUNCTION(x, y) 					\
	BUILT_IN_FUNCTION( x , word) 				\
	{ 							\
		double	num; 					\
								\
		GET_FLOAT_ARG(num, word); 			\
		errno = 0; 					\
		num = y (num); 					\
		MATH_RETVAL(num)				\
	}

#define MATH_FUNCTION2(x, y) 					\
	BUILT_IN_FUNCTION( x , word) 				\
	{ 							\
		int	level;					\
		double	num;					\
								\
		errno = 0;					\
		GET_INT_ARG(level, word);			\
		GET_FLOAT_ARG(num, word);			\
		num = y (level, num);				\
		MATH_RETVAL(num)				\
	}


MATH_FUNCTION(function_abs, fabs)
MATH_FUNCTION(function_ceil, ceil)
MATH_FUNCTION(function_floor, floor)

MATH_FUNCTION(function_exp, exp)
MATH_FUNCTION(function_log, log)
MATH_FUNCTION(function_log10, log10)

MATH_FUNCTION(function_cosh, cosh)
MATH_FUNCTION(function_sinh, sinh)
MATH_FUNCTION(function_tanh, tanh)
MATH_FUNCTION(function_acosh, acosh)
MATH_FUNCTION(function_asinh, asinh)
MATH_FUNCTION(function_atanh, atanh)

MATH_FUNCTION(function_cos, cos)
MATH_FUNCTION(function_sin, sin)
MATH_FUNCTION(function_tan, tan)
MATH_FUNCTION(function_acos, acos)
MATH_FUNCTION(function_asin, asin)

MATH_FUNCTION2(function_jn, jn)
MATH_FUNCTION2(function_yn, yn)

BUILT_IN_FUNCTION(function_atan, word)
{
	double	num, num1, num2;

	errno = 0;
	GET_FLOAT_ARG(num1, word);
	if (word && *word) 
	{
		GET_FLOAT_ARG(num2, word);
		num = atan2(num1, num2);
	} 
	else 
		num = atan(num1);

	MATH_RETVAL(num)
}

BUILT_IN_FUNCTION(function_unsplit, input)
{
	char *	sep;
	char *	word;
	char *	retval = NULL;

	GET_DWORD_ARG(sep, input);
	while ((word = new_next_arg(input, &input)))
		malloc_strcat_word(&retval, sep, word, DWORD_NO);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_serverctl, input)
{
	return serverctl(input);
}

BUILT_IN_FUNCTION(function_killpid, input)
{
	char *	pid_str;
	char *	sig_str;
	pid_t	pid;
	int	sig;
	int	retval = 0;

	GET_FUNC_ARG(sig_str, input);
	if (is_number(sig_str))
	{
		sig = my_atol(sig_str);
		if ((sig < 1) || (sig >= MY_SIG_MAX))
			RETURN_EMPTY;
	}
	else
	{
		for (sig = 1; sig < MY_SIG_MAX; sig++)
		{
			const char *	s;

			/* This never returns NULL */
			s = get_signal_name(sig);
			if (!my_stricmp(s, sig_str))
				goto do_kill;	/* Oh, bite me. */
		}

		RETURN_EMPTY;
	}

do_kill:
	while ((pid_str = next_func_arg(input, &input)))
	{
		pid = strtoul(pid_str, &pid_str, 10);
		if (kill(pid, sig) == 0)
			retval++;
	}

	RETURN_INT(retval);
}

BUILT_IN_FUNCTION(function_bindctl, input)
{
	return bindctl(input);
}

BUILT_IN_FUNCTION(function_logctl, input)
{
	return logctl(input);
}

/*
 * Joins the word lists in two different variables together with an
 * optional seperator string.
 * Usage:  $joinstr(seperator var1 var2)
 */
BUILT_IN_FUNCTION(function_joinstr, input)
{
	char	*sep;
	size_t	numvars;
	char **	vals = NULL;
	char **	freeit = NULL;
	char *	retval = NULL;
	size_t	varidx;

	GET_FUNC_ARG(sep, input)

	/* Apparently you can combine more than two variables... */
	for (numvars = 0; input && *input; numvars++) 
	{
		char *var;

		RESIZE(vals, vals, numvars + 1);
		RESIZE(freeit, freeit, numvars + 1);

		GET_FUNC_ARG(var, input)
		freeit[numvars] = vals[numvars] = get_variable(var);
	}

	/*
	 * Each pass takes the next word from every variable and joins
	 * them with 'sep'.  Stop when every variable is exhausted.
	 */
	for (;;)
	{
		char *	sub = NULL;
		int	more = 0;

		for (varidx = 0; varidx < numvars; varidx++)
			if (vals[varidx] && *vals[varidx])
				more = 1;
		if (!more)
			break;

		/* So now 'varidx' contains the number of variables we are joining. */
		for (varidx = 0; varidx < numvars; varidx++)
		{
			const char *word;

			/* Grab the next word from variable 'varidx'. */
			word = next_func_arg(vals[varidx], &vals[varidx]);

			/* If this is not the first variable, put in the separator */
			if (varidx > 0)
				malloc_strcat(&sub, sep);

			/* Add this word */
			malloc_strcat(&sub, nonull(word));
		}

		/* So now 'sub' contains the separated values from the variables */
		malloc_strcat_word(&retval, space, sub, DWORD_DWORDS);
		new_free(&sub);
	}

	for (varidx = 0; varidx < numvars; varidx++)
		new_free(&freeit[varidx]);

	new_free(&freeit);
	new_free(&vals);

	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_exec, input)
{
	char	*ret = NULL;
	char **args = NULL;
	int	count, *fds, foo;

	RETURN_IF_EMPTY(input);
	count = split_wordlist(input, &args, DWORD_YES);
	if (!count)
		RETURN_EMPTY;

	RESIZE(args, void *, count+1);
	args[count] = NULL;

	fds = open_exec_for_in_out_err(args[0], (char * const *)args);
	new_free(&args);

	if (fds)
		for (foo = 0; foo < 3; foo++)
			malloc_strcat_word(&ret, space, ltoa(fds[foo]), DWORD_NO);

	RETURN_MSTR(ret);
}

/*
 * getserial function:
 * arguments: <type> [...]
 * currently only 'HOOK' is available as a type, the arguments to the hook
 * type are a direction (+ or -) and a starting place  New types may be made
 * available later.
 */
#include "hook.h"

BUILT_IN_FUNCTION(function_getserial, input) {
    char *type, *sdir;
    int dir, from, serial;

    GET_FUNC_ARG(type, input);
    if (!type || !*type)
	RETURN_EMPTY;
    if (!my_stricmp(type, "HOOK")) {
	GET_FUNC_ARG(sdir, input);
	if (!strcmp(sdir, "+"))
	    dir = 1;
	else if (!strcmp(sdir, "-"))
	    dir = -1;
	else
	    RETURN_EMPTY;

	GET_INT_ARG(from, input);
	serial = hook_find_free_serial(dir, from, INVALID_HOOKNUM);
	RETURN_INT(serial);
    }

    RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_timerctl, input)
{
	return timerctl(input);
}

BUILT_IN_FUNCTION(function_outputinfo, input)
{
	if (get_who_from())
		return malloc_sprintf(NULL, "%s %s", level_to_str(get_who_level()), get_who_from());
	else
		return malloc_strdup(level_to_str(get_who_level()));
}

BUILT_IN_FUNCTION(function_levelwindow, input)
{
	Mask	mask, 
		window_mask;
	int	window = 0;
	int	server;
	int	i;
	char 	*rejects = NULL;

	GET_INT_ARG(server, input);
	str_to_mask(&mask, input, &rejects);	/* Errors are just ignored */
	new_free(&rejects);			/* I don't care... */

	while (traverse_all_windows2(&window))
	{
	    memset(&window_mask, 0, sizeof(window_mask));
	    get_window_mask(window, &window_mask);
	    if (get_window_server(window) != server)
		continue;

	    for (i = 0; BIT_VALID(i); i++)
		if (mask_isset(&mask, i) && mask_isset(&window_mask, i))
			RETURN_INT(get_window_user_refnum(window));
	}
	RETURN_INT(-1);
}

BUILT_IN_FUNCTION(function_serverwin, input)
{
	int     	sval = from_server;
	int		window;

	if (*input)
		GET_INT_ARG(sval, input);

	window = get_server_current_window(sval);
	if (window < 1)
		RETURN_INT(window);
	else
		RETURN_INT(get_window_user_refnum(window));
}

BUILT_IN_FUNCTION(function_metric_time, input)
{
	struct metric_time right_now;

	right_now = get_metric_time(NULL);
	return malloc_sprintf(NULL, "%ld %9.6f", right_now.mt_days, right_now.mt_mdays);
}

BUILT_IN_FUNCTION(function_windowctl, input)
{
        return windowctl(input);
}

/*
 * $numlines(<columns> <string>)
 * Returns the number of lines that <string> will occupy after final
 * display in a window with a width of <columns>, or nothing on error.
 */
BUILT_IN_FUNCTION(function_numlines, input)
{
	int cols;
	int numl = 0;
	char *strval;

	GET_INT_ARG(cols, input);
	if (cols < 1)
		RETURN_EMPTY;
	cols--;

	/* Normalize the line of output */
	strval = new_normalize_string(input, 0, NORMALIZE);
	prepare_display(-1, strval, cols, &numl, 0);
	new_free(&strval);
	RETURN_INT(numl+1);
}

/*
 * $strtol(<base> <number>)
 * Returns the decimal value of <number>, where number is a number
 * in base <base>. <base> must be higher than, or equal to 2, or
 * lower than, or equal to 36, or 0.
 * Returns empty on errors.
 * Written by howl
 */
BUILT_IN_FUNCTION(function_strtol, input)
{
	int	base;
	char *	number;
	intmax_t	retval;
	char *	after;

	if (!input || !*input) 
		RETURN_EMPTY;
	GET_INT_ARG(base, input);
	if (!input || !*input || (base != 0 && (base < 2 || base > 36)))
		RETURN_EMPTY;
	GET_FUNC_ARG(number, input);	/* Must not use GET_INT_ARG */

	retval = strtoimax(number, &after, base);
	/* Argh -- do we want to return error if invalid char found? */
	RETURN_INT(retval);
}

/*
 * $tobase(<base> <number>)
 * Returns the string value of decimal number <number>, converted to base
 * <base>. <base> must be higher than, or equal to 2, or lower than, or 
 * equal to 36.
 * Written by howl, from http://www.epicsol.org/~jnelson/base
 */
BUILT_IN_FUNCTION(function_tobase, input)
{
	int	c, base, len = 0, pos = 0, negate = 0;
	intmax_t	n, num;
	char *	string;
	const char 	table[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

	len = pos = 0;
	
	if (!input || !*input)
		RETURN_EMPTY;
	GET_INT_ARG(base, input);

	if (!input || !*input || base < 2 || base > 36)
		RETURN_EMPTY;

	if (*input == '-')
	{
		negate = 1;
		input++;
	}
	GET_INT_ARG(num, input);
	/* The exponent routine below doesn't work for 0 */
	if (num == 0)
		RETURN_INT(num);

	while (pow(base, len) <= num)
		len++;

	if (!len)
		RETURN_EMPTY;
	
	if (negate == 1)
		len++;

	string = new_malloc(len + 1);
	string[len] = 0;
	
	if (negate)
	{
		string[0] = '-';
		pos++;
		len--;
	}

	while (len-- > 0)
	{
		n = (intmax_t)pow(base, len),
		c = floor(num / n);
		string[pos] = table[c];
		pos++;
		num -= n * c;
	}

	return string;
}

BUILT_IN_FUNCTION(function_startupfile, input)
{
	if (startup_file)
		RETURN_STR(startup_file);
	RETURN_EMPTY;
}

/*
 * $mktime(year month day hour minute second dst)
 * - Requires at least six (6) arguments
 * - Returns -1 on error
 * - Refer to the mktime(3) manpage for instructions on usage.
 * Written by howl
 */
BUILT_IN_FUNCTION(function_mktime, input)
{
	int	ar[7], 
		pos;
	time_t	retval;
	struct tm tmtime;
	
	for (pos = 0; pos < 7 && input && *input; pos++) 
		GET_INT_ARG(ar[pos], input);
	
	if (pos < 6)
		RETURN_INT(-1);

	tmtime.tm_year = ar[0];
	tmtime.tm_mon = ar[1];
	tmtime.tm_mday = ar[2];
	tmtime.tm_hour = ar[3];
	tmtime.tm_min = ar[4];
	tmtime.tm_sec = ar[5];
	tmtime.tm_isdst = (pos > 6) ? ar[6] : -1;
	
	retval = mktime(&tmtime);
	RETURN_INT(retval);	
}

BUILT_IN_FUNCTION(function_hookctl, input)
{
        return hookctl(input);
}

BUILT_IN_FUNCTION(function_fix_arglist, input)
{
	ArgList *l;
	char *r;

	l = parse_arglist(input);
	r = print_arglist(l);
	if (r)
	{
		destroy_arglist(&l);
		return r;
	}
	destroy_arglist(&l);
	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_symbolctl, input)
{
	return symbolctl(input);
}

BUILT_IN_FUNCTION(function_levelctl, input)
{
	return levelctl(input);
}

BUILT_IN_FUNCTION(function_dbmctl, input)
{
	return dbmctl(input);
}

/*
 * Here's the plan -- we're going to do this over again a second time.
 *
 * $xform("<transformations>" "meta" "meta" text)
 *
 * Where the <transformation>s are supported by transform_string().
 * At the time i write this, they are:
 *	URL		URL encoding		(reversable, no meta)
 *	ENC		Base16 encoding		(reversable, no meta)
 *	B64		Base64 encoding		(reversable, no meta)
 *	CTCP		CTCP encoding		(reversable, no meta)
 *	AESSHA256	AES encryption using SHA256 of password	(reversable, requires meta)
 *
 * You can string together multiple transformations.  Any transformation
 * that requires a meta value (ie, a cipherkey) should be supplied after 
 * the transformations *in the correct order*.  After this should be the
 * plain text.  To apply a transformation, prefix its name with a plus sign
 * ("+") and to remove a transformation, prefix its name with a minus sign
 * ("-").  For example, +URL means url encode, and -URL means url decode.
 *
 * The transformations is a dword (must be surrounded by double quotes if 
 * it contains a space, which it will if you do multiple transformations).
 * The meta values are dwords (must be surrounded by double quotes if they
 * contain a space).  These two things make this function behave differently
 * than functions normally do, so this is a documented deviancy!
 *
 * Examples:
 * 	URL-encode a string	$xform(+URL this is a string)
 *	URL-decode a string	$xform(-URL this%20is%20a%20string)
 *	AESSHA256-cipher a string	$xform(+AESSHA256 password this is a string)
 *	AESSHA256-decipher a string	$xform(-AESSHA256 password <whatever>)
 *
 * More practical examples:
 * 1) Read binary data from a file, encrypt it, and url encode it again.
 *	@fd = open(file.txt R)
 *	@data = read($fd 1024)
 *	@cipher = xform("-CTCP +AESSHA256 +URL" password $data)
 *	@close($fd)
 *	msg someone $cipher
 *
 * Why does this work?  
 *  -- $read() returns ctcp-enquoted data, so -CTCP removes it
 *  -- Now we have binary data, so +AESSHA256 will cipher it
 *  -- Now we have ciphertext, so +URL will url encode it.
 *
 * We can send this to someone else, and they can put it in $cipher...
 *
 *	@newfd = open(newfile.txt W)
 *	@newdata = xform("-URL -AESSHA256 +CTCP" password $cipher)
 *	@writeb($newfd $newdata)
 *	@close($newfd)
 *
 * We did the reverse of the above:
 *  -- We -URL to recover the binary data
 *  -- We -AESSHA256 to decrypt it using the password
 *  -- We +CTCP to put it in a form we can use with $writeb().
 *
 * Viola!
 */
BUILT_IN_FUNCTION(function_xform, input)
{
#define MAX_TRANSFORMS 16
	char *	directives;
	int	x, i = 0;
	int *	types;
	char **	args;
	int *	encodings;

	char *	typestr;
	int	type;
	int	encodingx;
	char *	arg;
	int	numargs;

	char	*srcbuf, *destbuf, *ptr;
	size_t	srcbuflen, destbuflen, ptrbuflen;
	size_t	refbuflen;
	int	expand, overh;

	types = alloca(sizeof(int) * MAX_TRANSFORMS);
	memset(types, 0, sizeof(int) * MAX_TRANSFORMS);
	args = alloca(sizeof(char *) * MAX_TRANSFORMS);
	memset(args, 0, sizeof(char *) * MAX_TRANSFORMS);
	encodings = alloca(sizeof(int) * MAX_TRANSFORMS);
	memset(encodings, 0, sizeof(int) * MAX_TRANSFORMS);

	/*
	 * First we have to calculate how many args there are before
	 * the original text.  There is one arg for the directives,
	 * and then we have to check each directive to see how many 
	 * args it takes.
	 */
	GET_DWORD_ARG(directives, input)
	while ((typestr = next_arg(directives, &directives)))
	{
	    if (*typestr == '+')
		typestr++, encodingx = 1;
	    else if (*typestr == '-')
		typestr++, encodingx = 0;
	    else
		encodingx = 1;

	    if ((type = lookup_transform(typestr, &numargs, &expand, &overh)) > -1)
	    {
		if (numargs == 1)
			GET_DWORD_ARG(arg, input)
		else
			arg = NULL;

		types[i] = type;
		encodings[i] = encodingx;
		args[i] = arg;
		i++;

		if (i == MAX_TRANSFORMS)
			break;
	    }
	}

	refbuflen = strlen(input);
	srcbuf = (char *)new_malloc(refbuflen * 10 + 256);
	destbuf = (char *)new_malloc(refbuflen * 10 + 256);

	strlcpy(srcbuf, input, refbuflen + 1);
	srcbuflen = refbuflen;
	destbuflen = refbuflen * 10 + 256;

	for (x = 0; x < i; x++)
	{
		ptrbuflen = transform_string(types[x], encodings[x], args[x],
				srcbuf, srcbuflen, destbuf, destbuflen);

		/*
		 * Encoders return (ssize_t)-1 on failure, which arrives here
		 * as a huge size_t.  Treat a failure (or any nonsense length)
		 * as an empty result rather than indexing off the buffer.
		*/
		if ((ssize_t)ptrbuflen < 0 || ptrbuflen >= destbuflen)
		{
			ptrbuflen = 0;
			*destbuf = 0;
		}
		ptr = srcbuf;
		srcbuf = destbuf;
		srcbuflen = ptrbuflen;
		destbuf = ptr;
		destbuflen = refbuflen * 10 + 256;
	}

	new_free(&destbuf);
	srcbuf[srcbuflen] = 0;
	RETURN_MSTR(srcbuf);
}


BUILT_IN_FUNCTION(function_curcmd, unused) {
	RETURN_STR(current_command);
}

/* 
 * is8bit(s) returns the index number of the first character of string
 * s that is a 8-bit character. Possible use: "discovers" (?) Unicode or
 * whatever. Returns -1 if nil (0) 8-bit characters are found.
 */
BUILT_IN_FUNCTION(function_is8bit, input) {
	int n = 0, l;
	if (!input || !*input)
		RETURN_EMPTY;
	l = strlen (input);
	for (n = 0; n < l; n++)
		if (input[n] & 0x80)
			RETURN_INT(n);
	RETURN_INT(-1);
}

/* Returns the result of num_code_points(). D'oh! */
BUILT_IN_FUNCTION(function_isutf8, input)
{
	if (!input || !*input)
		RETURN_EMPTY;
	RETURN_INT(num_code_points(input));
}

/*
 * This function converts a delimited string (ie, $PATH) into a dword list.
 *  $splitw(: $PATH) -> /bin /usr/bin "/home/user/my programs/" ...
 */
BUILT_IN_FUNCTION(function_splitw, input)
{
	char *	delim_str;
	int	delim;
	char **	wordl;
	int 	wordc;
	char *	retval;
	ptrdiff_t	offset;

	/* The delimiter is the first code point in the first argument. */
	GET_DWORD_ARG(delim_str, input);
	while ((delim = next_code_point2(delim_str, &offset, 0)) == -1)
		delim_str++;

	if (!(wordc = new_split_string(input, &wordl, delim)))
		RETURN_EMPTY;

	/* unsplitw() disposes of "wordl" for us. */
	retval = unsplitw((char ***)&wordl, wordc, DWORD_YES);
	RETURN_MSTR(retval);
}

/*
 * Usage: $strptime("strftime format" textual string)
 * -- This function does the reverse of $strftime().  It converts 
 *    "textual string" into a $time() value, if and only if "textual string" 
 *    is the representation of that $time() value as created by strftime().  
 *    Got it? 
 */
BUILT_IN_FUNCTION(function_strptime, input)
{
	struct tm	timeptr;
	char *		format;
	time_t		the_time;

	GET_DWORD_ARG(format, input);

	/* strptime() only fills in the fields named in 'format' */
	memset(&timeptr, 0, sizeof(timeptr));
	timeptr.tm_isdst = -1;

	/* strptime() is required by Issue 5 */
	if (!(strptime(input, format, &timeptr)))
		RETURN_EMPTY;

	the_time = mktime(&timeptr);
	RETURN_INT(the_time);
}

/*
 * This function will return 1 if the argument is an expression that
 * appears to pass a basic syntax text.  The basic syntax test requires
 * that the first character either be a { or a ( and contain a matching
 * number of }s or )s.  We do this by calling my_next_expr() which is 
 * what the command parser does anyways.
 * 
 * What this function does NOT do is tell you whether or not what is 
 * inside your block makes any sense.  That's not possible to tell 
 * without running it.  All we can tell you is if it will be rejected
 * do to mismatched {} or ()s.
 */
BUILT_IN_FUNCTION(function_check_code, input)
{
	char type;

	while (input && *input && isspace(*input))
		input++;

	if (input == NULL || (*input != '{' && *input != '('))
		RETURN_INT(-1);		/* Not a block statement or expr */

	type = *input;
	if (!next_expr_failok(&input, type))
		RETURN_INT(-2);		/* Unmatched brace or paren */

	while (input && *input && isspace(*input))
		input++;

	if (input == NULL || *input)
		RETURN_INT(-3);		/* Stuff after trailing } */

	RETURN_INT(0);			/* Looks ok to me */
}


BUILT_IN_FUNCTION(function_channellimit, word)
{
	char	*channel;
	char    *retval = (char *) 0;
	int	limit;

	do
	{
		channel = next_func_arg(word, &word);
		if ((!channel || !*channel) && retval)
			break;

		limit = get_channel_limit(channel, from_server);
		malloc_strcat_word(&retval, space, ltoa(limit), DWORD_DWORDS);
	}
	while (word && *word);

	RETURN_MSTR(retval);
}


/*
 * Here is the "plan": we allow the user to either do: 
 *
 *   echo $xform(iconv FROMCODE/TOCODE[/OPTION] stuff) 
 *
 * which is heaps expensive, because it /opens/ and 
 * /closes/ an iconv_t descriptor for each usage. 
 *   Or the user can control this stuff herself, by first
 * opening the iconv descriptor manually, and then refering to
 * its identifier thusly:
 *
 *   @ id = xform(add FROMCODE/TOCODE[/OPTION])
 *   echo $xform(+iconv $id stuff)
 *
 * This will allow for a reversal of the encoding like:
 *   echo $xform(-iconv $id stuff)
 *
 * The identifier will be closed by doing:
 *
 *   @ iconvctl(remove $id)
 *
 * A list of (occupied) identiers will accessable by:
 *
 *   echo $iconvctl(list)
 *
 * And a specific identifiers specification will be available by:
 *
 *   echo $iconvctl(get $id)
 *
 * Other functionality may or may not be added at
 * a later point of time.
 */

char *function_iconvctl (char *input)
{
	size_t len, pos;
	char *listc;
	int id;
	int intarg;

	iconv_t forward, reverse;

	GET_FUNC_ARG(listc, input);
	len = strlen(listc);

	/*
	 * Add descriptor to the first available "slot",
	 * or extend the list by one, and use the last "slot".
	 */
	if (!my_strnicmp(listc, "ADD", len))
	{
		GET_FUNC_ARG(listc, input);
		if (my_iconv_open(&forward, &reverse, listc))
			RETURN_EMPTY;
		
		/* Do we need to initiate the list? */
		if (iconv_list_size == 0)
		{
			iconv_list = (struct Iconv_stuff **) new_malloc(sizeof(struct Iconv_stuff *));
			iconv_list_size = 1;
			iconv_list[0] = NULL;
		}

		/* Is there an empty "slot"? */
		for (id = 0; id < iconv_list_size; id++)
			if (iconv_list[id] == NULL)
				break;
		
		/* Do we need to realloc the list? */
		if (id == iconv_list_size)
		{
			iconv_list_size++;
			new_realloc((void **) &iconv_list, 
				sizeof(struct Iconv_stuff *) * iconv_list_size);	
		}
		
		/* Allocate a structure. */
		iconv_list[id] = (struct Iconv_stuff *) new_malloc(sizeof(struct Iconv_stuff));
		
		/* Do this stuff... */
		iconv_list[id]->forward = forward;
		iconv_list[id]->reverse = reverse;
		iconv_list[id]->stuff = malloc_strdup(listc);
		
		/* Return identifier. */
		RETURN_INT(id);
	}

	if (iconv_list_size == 0)
		RETURN_EMPTY;

	/*
	 * Return a list of used identifiers.
	 */
	if (!my_strnicmp(listc, "LIST", len)) 
	{
		char *retval = NULL;
		for (id = 0; id < iconv_list_size; id++)
			if (iconv_list[id] != NULL && iconv_list[id]->stuff != NULL)
				malloc_strcat_wordlist(&retval, space, ltoa(id));
		RETURN_MSTR(retval);
	}

	/* 
	 * Return list size.
	 */
	 if (!my_strnicmp(listc,"SIZE", len))
	 	RETURN_INT(iconv_list_size);

	/*
	 * Return the stuff from a given identifier; 
	 * 0 if NULL, and nothing if too high.
	 */
	if (!my_strnicmp(listc, "GET", len))
	{
		GET_INT_ARG(intarg, input);
		
		if (intarg >= iconv_list_size || intarg < 0)
			RETURN_EMPTY;
		if (iconv_list[(size_t) intarg] == NULL)
			RETURN_INT(0);
		RETURN_STR(iconv_list[(size_t) intarg]->stuff);
	}

	/*
	 * Remove a given identifier from the list, and
	 * truncate the identifier was the last of the list.
	 *
	 * Return 0 if unsuccessful, 1 if successful.
	 */
	if (!my_strnicmp(listc, "REMOVE", len))
	{
		GET_INT_ARG(intarg, input);
		if (intarg >= iconv_list_size || intarg < 0)
			RETURN_EMPTY;
		id = (size_t) intarg;
		if (iconv_list[id] == NULL && id + 1 != iconv_list_size)
			RETURN_INT(0);
		if (iconv_list[id] != NULL)
		{
			iconv_close(iconv_list[id]->forward);
			iconv_close(iconv_list[id]->reverse);
			new_free(&iconv_list[id]->stuff);
			new_free(&iconv_list[id]);
			iconv_list[id] = NULL;
		}

		/* Check the last slots. If 1 or more is "empty", realloc. */
		for (pos = iconv_list_size - 1;
			pos > 0 && iconv_list[pos] == NULL; pos--);
		if (((iconv_list_size -1) - pos) > 0)
		{
			iconv_list_size = pos + 1;
			if (iconv_list[iconv_list_size - 1] == NULL)
			{
				new_free(&iconv_list);
				iconv_list = NULL;
				iconv_list_size = 0;
			}
			else
			{
				new_realloc((void **) &iconv_list, iconv_list_size * 
					sizeof(struct Iconv_stuff *));
			}
		}
		RETURN_INT(1);
	}

	RETURN_EMPTY;
}

BUILT_IN_FUNCTION(function_channelsyncing, word)
{
	char *	channel;
	char *	serverstr;
	int	servref;
	int	retval;

	GET_FUNC_ARG(channel, word);
	GET_FUNC_ARG(serverstr, word);
	servref = serverdesc_lookup(serverstr);

	retval = channel_is_syncing(channel, servref);
	RETURN_INT(retval);
}

#if 0
void	help_topics_commands(FILE *);
void	help_topics_functions(FILE *);
void	help_topics_scripts(FILE *);
void	help_topics_bind(FILE *);
void	help_topics_ctcp(FILE *);
void	help_topics_on(FILE *);
void	help_topics_set(FILE *);
void	help_topics_window(FILE *);

void    help_topics_functions (FILE *f)
{
        int     x;

        for (x = 0; built_in_functions[x].name; x++)
                fprintf(f, "function %s\n", built_in_functions[x].name);
}

void	help_topics_scripts (FILE *f)
{
	char *	dir;
	DIR *	d;
	struct dirent *e;

	dir = alloca(1024);
	snprintf(dir, 1024, "../script");
	if (!(d = opendir(dir)))
	{
		yell("Could not open dir %s", dir);
		return;
	}

	while ((e = readdir(d)))
	{
		if (*e->d_name == '.')
			continue;
		fprintf(f, "script %s\n", e->d_name);
	}

	closedir(d);
}

BUILT_IN_FUNCTION(function_help_topics, word)
{
	FILE *f;

	if (!(f = fopen("help_topics.txt", "w")))
	{
		yell("Could not open \"help_topics.txt\"");
		RETURN_EMPTY;
	}

	help_topics_commands(f);
	help_topics_functions(f);
	help_topics_scripts(f);
	help_topics_bind(f);
	help_topics_ctcp(f);
	help_topics_on(f);
	help_topics_set(f);
	help_topics_window(f);
	fclose(f);
	say("Done.  Check help_topics.txt");
	RETURN_EMPTY;
}
#endif

/*
 * $chankey(servref #channel) - return the +k key for a channel.
 *
 * Arguments:
 *  $0 - servrer - A server refnum
 *  $1 - #channel - A channel
 *
 * Return Value:
 *	empty_string	- Either 
 *			  1. 'refnum' not provided, or 
 *			  2. '#channel' not provided, or
 *			  3. You're not on '#channel' on 'refnum', or
 *			  4. #channel doesn't have a key (mode +k)
 *	anything else	- The mode +k key for #channel on server 'refnum'
 */
BUILT_IN_FUNCTION(function_chankey, input)
{
	int		refnum = -1;
	const char *	channel;
	const char *	key;

	GET_INT_ARG(refnum, input);
	GET_FUNC_ARG(channel, input);

	key = get_channel_key(channel, refnum);
	RETURN_STR(key);
}

#ifdef HAVE_PYTHON

BUILT_IN_FUNCTION(function_python, input)
{
	return python_eval_expression ( input );
}

BUILT_IN_FUNCTION(function_pydirect, input)
{
	const char *	py_funcname;

	GET_FUNC_ARG(py_funcname, input)
	return call_python_directly(py_funcname, input);
}

#endif

/*
 * $json_error() - show the parse error the from the last json_explode()
 *
 * Returns the parse error from the last $json_explode() call, or an empty
 * string if the last $json_explode() call succeeded.
 */
static char *json_last_error;

BUILT_IN_FUNCTION(function_json_error, input)
{
	RETURN_STR(json_last_error);
}

/*
 * $json_explode(var json) - deserialise a JSON string into an assign var
 *
 * Arguments:
 *  $0 - var - An assign variable
 *  $1 - json - A valid JSON string
 *
 * Returns an empty string on failure or 1 on success.
 */
static void explode_json_object (const char *var, cJSON *item)
{
	if (cJSON_IsFalse(item))
		add_var_alias(var, "0", 0);
	else if (cJSON_IsTrue(item))
		add_var_alias(var, "1", 0);
	else if (cJSON_IsNull(item))
		add_var_alias(var, NULL, 0);
	else if (cJSON_IsNumber(item))
		add_var_alias(var, cJSON_GetValueAsString(item), 0);
	else if (cJSON_IsString(item))
		/* XXXX Do not look behind the curtain */
		add_var_alias(var, item->valuestring, 0);
	else if (cJSON_IsArray(item) || cJSON_IsObject(item))
	{
		int	n;
		cJSON *	subitem;
		char *	subvar = NULL;
		char *	subitem_name = NULL;

		for (subitem = item->child, n = 0; subitem; subitem = subitem->next, n++)
		{
			/* XXXX Do not look behind the curtain */
			if (subitem->name)
			{
				const unsigned char *   in;
				char *                  out;

				/*
				 * The name must be mangled to be suitable as an
				 * ASSIGN: ASCII letters and digits stay, and every
				 * other character becomes one '_' -- one per code
				 * point, not per byte, so "é" is "_", not "__".
				 */
				malloc_strcpy(&subitem_name, subitem->name);
				out = subitem_name;
				for (in = (const unsigned char *)subitem->name; *in; in++)
				{
					if (*in < 0x80)
						*out++ = isalnum(*in) ? (char)*in : '_';
					else if (*in >= 0xC0)
						*out++ = '_';   /* Starts a code point */
					/* else: a continuation byte, already counted */
				}
				*out = 0;
				malloc_sprintf(&subvar, "%s.%s", var, subitem_name);
			}
			else
				malloc_sprintf(&subvar, "%s.%d", var, n);


			explode_json_object(subvar, subitem);
		}

		new_free(&subitem_name);
		new_free(&subvar);
	}
	else
		yell("Odd cJSON type in $json_explode");
}	

BUILT_IN_FUNCTION(function_json_explode, input)
{
	const char *	var;
	cJSON *		root;
	size_t		error = 0;

	GET_FUNC_ARG(var, input);
	if (!(root = cJSON_Parse(input, 0, &error)))
	{
		malloc_sprintf(&json_last_error, "JSON parse error at position %u", (unsigned)error);
		RETURN_EMPTY;
	}

	new_free(&json_last_error);
	explode_json_object(var, root);
	cJSON_DeleteItem(&root);
	RETURN_INT(1);
}

/*
 * $json_implode(var) - serialise a Structure assign var into a JSON string
 *
 * Arguments:
 *  $0 - var - An assign variable
 *
 * Returns an empty string on failure or a valid JSON string on success.
 */
static int implode_struct_var(char *var, cJSON *parent)
{
	char **sublist;
	int count;
	int i;
	const char *name = strrchr(var, '.');
	int err = 0;

	if (name)
		name++;
	else
		name = var;

	sublist = get_subarray_elements(var, &count, VAR_ALIAS);

	if (count == 0)
	{
		char *var_text;

		var_text = get_variable(var);
		if (!cJSON_AddStringToObject(parent, name, var_text))
		{
			malloc_sprintf(&json_last_error, "$%s is not valid UTF-8", var);
			err = EILSEQ;
		}
		new_free(&var_text);
	}
	else
	{
		cJSON *child = cJSON_CreateObject();

		if (child)
		{
			cJSON_AddItemToObject(parent, name, child);

			for (i = 0; i < count && err == 0; i++)
				err = implode_struct_var(sublist[i], child);
		}
		else
		{
			yell("cJSON_CreateObject() returned NULL");
			err = ENOMEM;
		}
	}

	for (i = 0; i < count; i++)
		new_free(&sublist[i]);
	new_free(&sublist);
	return err;
}

#define KWARG_STR_TO_LOCAL(x)						\
	do {								\
		if ((x)) {						\
			char *kw_ = (char *)(intptr_t)(x);		\
			(x) = LOCAL_COPY(kw_);				\
			new_free(&kw_);					\
		}							\
	} while (0)

BUILT_IN_FUNCTION(function_json_implode, input)
{
	const char *	var = NULL;
	const char *	canon_var;
	cJSON *		root;
	char **		sublist;
	int		count;
	int 		i;
	char *		json = NULL;
	int 		err = 0;
	int		compact = 1;

	struct kwargs kwargs[] = {
		{ "root", KWARG_TYPE_STRING, &var, 1 },
		{ "compact", KWARG_TYPE_BOOL, &compact, 1 },
		{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
	};

	if (input && *input == '{')
	{
		parse_kwargs(kwargs, input);
		KWARG_STR_TO_LOCAL(var);
	}
	else
		GET_FUNC_ARG(var, input);

	RETURN_IF_EMPTY(var);
	canon_var = remove_brackets(var, NULL);

	sublist = get_subarray_elements(canon_var, &count, VAR_ALIAS);
	new_free(&canon_var);
	
	if (count == 0)
		RETURN_EMPTY;

	root = cJSON_CreateObject();
	new_free(&json_last_error);

	if (root)
	{
		for (i = 0; i < count && err == 0; i++)
			err = implode_struct_var(sublist[i], root);

		if (err == 0)
		{
			if (compact)
				json = cJSON_Generate(root, true_);
			else
				json = cJSON_Generate(root, false_);
		}
		cJSON_DeleteItem(&root);
	}

	for (i = 0; i < count; i++)
		new_free(&sublist[i]);
	new_free(&sublist);

	RETURN_MSTR(json);
}

BUILT_IN_FUNCTION(function_uuid4, input)
{
	char *retval;

	if (!my_stricmp(input, "NODASHES"))
		retval = uuid4_generate_no_dashes();
	else
		retval = uuid4_generate();

	RETURN_MSTR(retval);	/* Never pass function call to RETURN_* */
}

BUILT_IN_FUNCTION(function_execctl, input)
{
	char *retval;
	retval = execctl(input);	
	RETURN_MSTR(retval);	/* Never pass function call to RETURN_* */
}

BUILT_IN_FUNCTION(function_cp437test, input)
{
	char *		my_string;
	size_t		my_string_len;
	char *		result;
	size_t		resultlen = 0;
	unsigned int	i;

	my_string_len = 257;
	my_string = alloca(my_string_len);

	for (i = 0; i < 256; i++)
		my_string[i] = (unsigned char)(i + 1);
	my_string[256] = 0;

	result = cp437_to_utf8(my_string, my_string_len, &resultlen);
	say("%s", result);
	RETURN_MSTR(result);
}

BUILT_IN_FUNCTION(function_jsontest, input)
{
	char *name1 = NULL, *flag = NULL;
	struct kwargs kwargs[] = {
		{ "name1", KWARG_TYPE_STRING, &name1, 1 },
		{ "flag", KWARG_TYPE_STRING, &flag, 1 },
		{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
	};

	if (input && *input == '{')
		parse_kwargs(kwargs, input);
	else
		say("jsontest: invalid input (must be json object)");

	if (name1)
		say("name1 is %s", name1);
	if (flag)
		say("flag is %s", flag);
	RETURN_EMPTY;
}


/* XXX I never wanted this to get out of control.... */
/*
 * $rgb() - Convert various 24-bit color representations to ircii codes
 * 
 * Arguments:
 *	All of the following things are supported.
 *	Nothing else is guaranteed, either forwards or backwards compatability.
 *
 *	There are two arguments, a fg color, and a bg color.
 *	Each of these colors may be represented in the following ways:
 *	   (1) A hyphen, representing an ommited value
 *	   (2) Three space-separated base-10 numbers
 *	   (3) Three comma-separated base-10 numbers
 *	   (4) A Hash followed by 6 hex-digits 
 *	The colors are always separated by a space.
 *	You can mix and match the two colors however you want.
 *
 * Return value:
 *	A ^X sequence that sets the 24-bit fg and bg colors
 *	If you really don't want the ^X (why?) use the json flags.
 */

#define HEX2NUM(x)   ( (x) >= '0' && (x) <= '9' ? (x) - '0'   \
					        : (x) >= 'A' && (x) <= 'F' ? (x) - 'A' + 10  \
					                                   : (x) >= 'a' && (x) <= 'f' ? (x) - 'a' + 10  \
                                                                           : 0 )

BUILT_IN_FUNCTION(function_rgb, input)
{
	/*
	 * If you look at the comments above, I make a lot of promises about
	 * how you're allowed to specify, and mix and match, your arguments.
	 * The arguments could be 1 word, it could be 3, 4, or even 6 words.
	 * One way to go about this is to permute the 2^4 choices, and figure
	 * out how to make sense of them.
 	 *
	 *	Type	fg	bg
	 *	1	-	- (or omitted)
	 *	2	-	1 2 3
	 *	3	-	1,2,3
	 *	4	-	#aabbcc
	 *	5	1 2 3	- (or omitted)
	 *	6	1 2 3	1 2 3
	 *	7	1 2 3	1,2,3
	 *	8	1 2 3	#aabbcc
	 *	9	1,2,3	- (or omitted)
	 *	10	1,2,3	1 2 3
	 *	11	1,2,3	1,2,3
	 *	12	1,2,3	#aabbcc
	 *	13	#aabbcc	- (or omitted)
	 *	14	#aabbcc	1 2 3
	 *	15	#aabbcc	1,2,3
	 *	16	#aabbcc #aabbcc
	 *
	 * One syntax rule that we firmly establish is that
 	 *	FG colors are separated by a space from BG colors
	 * that is,
	 *	Commas are only used to seperate parts of a color
	 * So...
	 *	- If we see a hyphen (-) we know that is a color
	 *	- If the word leads with #, we know that is a color
	 *	- If the word contains two commas, we know that is a color
	 *	- Otherwise, we know it is a three-word color.
	 * The bg color is always optional
	 */
	intmax_t	fg_r = -1, fg_g = -1, fg_b = -1;
	intmax_t	bg_r = -1, bg_g = -1, bg_b = -1;
	intmax_t	work_r, work_g, work_b;
	int		attr = 1;
	char *		retval_str;
	char *		fg_color_str;
	char *		bg_color_str;
	int		parsing_fg;

	RETURN_IF_EMPTY(input);

	while (*input && my_isspace(*input))
		input++;

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "r",    KWARG_TYPE_INTEGER, &fg_r, 1 },
			{ "bg_r", KWARG_TYPE_INTEGER, &bg_r, 1 },
			{ "g",    KWARG_TYPE_INTEGER, &fg_g, 1 },
			{ "bg_g", KWARG_TYPE_INTEGER, &bg_g, 1 },
			{ "b",    KWARG_TYPE_INTEGER, &fg_b, 1 },
			{ "bg_b", KWARG_TYPE_INTEGER, &bg_b, 1 },
			{ "attr", KWARG_TYPE_BOOL, &attr, 0 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		parse_kwargs(kwargs, input);
	}
	else
	{
		for (parsing_fg = 1; parsing_fg >= 0; parsing_fg--)
		{
			char *	work_arg;

			/* I would want to initialize work_r|g|b, but clang objects to that */

			/* The caller is not required to specify a bg color */
			if (parsing_fg == 0 && (!input || !*input))
				continue;

			GET_FUNC_ARG(work_arg, input);

			/* A hyphen means we're skipping this color */
			if (*work_arg == '-')
				continue;

			else if (*work_arg == '#')
			{
				char r1 = 0, r2 = 0, g1 = 0, g2 = 0, b1 = 0, b2 = 0;

				work_arg++;
#define next_byte_or_fail(src, var)   if (* src ) var = * src ++; else RETURN_EMPTY;
#define must_be_hex_digit(var) if (strchr("0123456789ABCDEFabcdef", (int) var) == NULL) RETURN_EMPTY;

				next_byte_or_fail(work_arg, r1)
				must_be_hex_digit(r1)
				next_byte_or_fail(work_arg, r2)
				must_be_hex_digit(r2)
				next_byte_or_fail(work_arg, g1)
				must_be_hex_digit(g1)
				next_byte_or_fail(work_arg, g2)
				must_be_hex_digit(g2)
				next_byte_or_fail(work_arg, b1)
				must_be_hex_digit(b1)
				next_byte_or_fail(work_arg, b2)
				must_be_hex_digit(b2)

				work_r = HEX2NUM(r1) * 16 + HEX2NUM(r2);
				work_g = HEX2NUM(g1) * 16 + HEX2NUM(g2);
				work_b = HEX2NUM(b1) * 16 + HEX2NUM(b2);
			}

			else if (charcount(work_arg, ',') == 2)
			{
				char *rstr, *gstr, *bstr;
				rstr = work_arg;
				if ((gstr = strchr(rstr, ',')) == NULL)
					RETURN_EMPTY;
				*gstr++ = 0;
				if ((bstr = strchr(gstr, ',')) == NULL)
					RETURN_EMPTY;
				*bstr++ = 0;

				work_r = strtoimax(rstr, NULL, 10);
				work_g = strtoimax(gstr, NULL, 10);
				work_b = strtoimax(bstr, NULL, 10);
			}

			else
			{
				GET_INT_ARG(work_r, work_arg);		/* <- NOTICE! */
				GET_INT_ARG(work_g, input);
				GET_INT_ARG(work_b, input);
			}

			/* All values must be reasonable */
			if (work_r < 0 || work_r > 255)
				continue;
			if (work_g < 0 || work_g > 255)
				continue;
			if (work_b < 0 || work_b > 255)
				continue;

			if (parsing_fg == 1)
			{
				fg_r = work_r;
				fg_g = work_g;
				fg_b = work_b;
			}
			else if (parsing_fg == 0)
			{
				bg_r = work_r;
				bg_g = work_g;
				bg_b = work_b;
			}
			else
				break;		/* Something has gone wrong */
		}
	}

	fg_color_str = alloca(10);
	bg_color_str = alloca(10);

	/* Then finally format the results */
	/*
	 * I hate this and I hate all the tooling that made me do this.
	 */
	if (fg_r >= 0 && fg_g >= 0 && fg_b >= 0)
		snprintf(fg_color_str, 9, "%02hhX%02hhX%02hhX", 
						(unsigned char)(fg_r & 0xff), 
						(unsigned char)(fg_g & 0xff),
						(unsigned char)(fg_b & 0xff));
	else
		*fg_color_str = 0;

	if (bg_r >= 0 && bg_g >= 0 && bg_b >= 0)
		snprintf(bg_color_str, 9, "%02hhX%02hhX%02hhX", 
						(unsigned char)(bg_r & 0xff), 
						(unsigned char)(bg_g & 0xff),
						(unsigned char)(bg_b & 0xff));
	else
		*bg_color_str = 0;

	retval_str = NULL;
	if (attr)
		malloc_sprintf(&retval_str, COLOR_EXTENDED_TAG_STR "{#%s,%s}", fg_color_str, bg_color_str);
	else
		malloc_sprintf(&retval_str, "%s,%s", fg_color_str, bg_color_str);

	RETURN_MSTR(retval_str);
}


/*
 * Pledge is supported only on OpenBSD. FreeBSD support is undergoing
 * development.
 *
 * This system call restricts epic5 process to certain system operations
 * taking "promises" string as argument, for example, if there are no
 * "exec" and "id" promises, epic5 won't be able to execve() another
 * process, if there are no "wpath", "cpath" and "fattr" - writes and
 * file creation won't be possible, but it will prevent /log from
 * working.
 *
 * If epic5 will try to execute operations which are not permitted by
 * promises, the process will be killed. This can be changed by "error"
 * promise, in that case ENOSYS will be returned to unsupported
 * operation.
 *
 * This approach allows to raise security level of the system, because
 * user can choose operations that he is intended to do with the client,
 * and forbid any unwanted behavior, which intruder also won't be able
 * to use in case of security incident in the client.
 *
 * This functionality is intended for audience which understands how
 * unix processes works and what permissions they want to grant to epic5
 * process.
 *
 * Minimum set of promises for epic5 is (no logging, no /exec):
 *
 *     stdio rpath inet dns tty proc
 *
 * Possible usage:
 *
 * if (pledge(stdio rpath inet dns tty proc) == 0) {
 *     xecho -b Successfully pledged!
 * } else {
 *     xecho -b Pledge failed!
 * }
 *
 * https://man.openbsd.org/pledge
 *
 */
BUILT_IN_FUNCTION(function_pledge, input)
{
	const char *	promises = NULL;
	const char *	execpromises = NULL;
	int		test = 0;

	while (input && *input && my_isspace(*input))
		input++;

	if (input && *input == '{')
	{
		struct kwargs kwargs[] = {
			{ "promises", KWARG_TYPE_STRING, &promises, 0 },
			{ "execpromises", KWARG_TYPE_STRING, &execpromises, 0 },
			{ "test", KWARG_TYPE_BOOL, &test, 0 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		parse_kwargs(kwargs, input);
		KWARG_STR_TO_LOCAL(promises);
		KWARG_STR_TO_LOCAL(execpromises);
	}
	else
		promises = input;

#ifdef HAVE_PLEDGE
	if (test)
		RETURN_INT(1);
	else
		RETURN_INT(pledge(promises, execpromises));
#else
	if (test)
		RETURN_INT(0);
	else
		RETURN_EMPTY;
#endif
}

/*
 * Unveil is supported only on OpenBSD. FreeBSD support is undergoing
 * development.
 *
 * This system call hides filesystem from epic5 process, best explained
 * by the example:
 *
 * @ unveil(/home/user/work/epic5/script r)
 * @ unveil(/home/user/irclogs rwc)
 * @ unveil()
 *
 * Such usage will allow the client to access script directory in
 * read-only mode and logs directory for writing and creating log files.
 * In case of compromise epic5 won't be able to access to other files in
 * the system, for example, it won't be able to get your ~/.ssh keys.
 *
 * After unveil() with no arguments no future calls to it are available,
 * and filesystem becomes locked.
 *
 * The function returns 0 on success, -1 on error.
 *
 * There are special notes:
 *
 * - use full paths, don't use ~ and ~user modifiers
 * - don't forget to unveil() paths to your shell for /exec (it grabs
 *   the shell from '/set shell' to execute commands, if you don't
 *   specify -direct flag)
 * - if you connect to ssl servers - unveil() path to ssl cert file
 * - if you don't use pledge() with dns promise - unveil()
 *   /etc/resolv.conf
 *
 * https://man.openbsd.org/unveil
 *
 */
BUILT_IN_FUNCTION(function_unveil, input)
{
	const char *	path = NULL;
	const char *	permissions = NULL;
	intmax_t	test = 0;
	int		close = 0;

	if (!input)
		RETURN_EMPTY;

	while (*input && my_isspace(*input))
		input++;

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "path", KWARG_TYPE_STRING, &path, 0 },
			{ "permissions", KWARG_TYPE_STRING, &permissions, 0 },
			{ "test", KWARG_TYPE_INTEGER, &test, 0 },
			{ "close", KWARG_TYPE_BOOL, &close, 0 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		parse_kwargs(kwargs, input);
		KWARG_STR_TO_LOCAL(path);
		KWARG_STR_TO_LOCAL(permissions);
	}
	else
	{
		/* no future unveil() calls are allowed, FS becomes closed */
		if (!*input)
			close = 1;
		else
		{
			GET_DWORD_ARG(path, input);
			GET_DWORD_ARG(permissions, input);
		}
	}


#ifdef HAVE_UNVEIL
	if (test)
		RETURN_INT(1);
	else if (close)
		RETURN_INT(unveil(NULL, NULL));
	else
		RETURN_INT(unveil(path, permissions));
#else
	if (test)
		RETURN_INT(0);
	else
		RETURN_EMPTY;
#endif
}

BUILT_IN_FUNCTION(function_sequence_point, input)
{
	RETURN_INT(sequence_point);
}

BUILT_IN_FUNCTION(function_tags, input)
{
	RETURN_STR(Tags);
}

BUILT_IN_FUNCTION(function_hex, input)
{
	intmax_t	digits = 0;
	intmax_t	value = 0;
	char *		retval = NULL;

	if (*input == '{')
	{
		struct kwargs kwargs[] = {
			{ "digits", KWARG_TYPE_INTEGER, &digits, 1 },
			{ "value", KWARG_TYPE_INTEGER, &value, 1 },
			{ NULL, KWARG_TYPE_SENTINEL, NULL, 0 }
		};

		parse_kwargs(kwargs, input);
	}
	else
	{
		GET_INT_ARG(digits, input);
		GET_INT_ARG(value, input);
	}

	if (value < 0)
		RETURN_EMPTY;
	/* I'm sorry, but don't be unreasoanble here */
	if (digits < 1 || digits > 100)
		RETURN_EMPTY;

	/* 32 digits will hold any (intmax_t) anyways, but who's counting? */
	retval = new_malloc(digits + 33);
	snprintf(retval, digits + 33, "%*.*jX", (int)digits, (int)digits, (uintmax_t)value);
	RETURN_MSTR(retval);
}

/*
 * $pbkdf2(password)	- Create a PBKDF2 cipherkey from your weak password
 *
 * Arguments:
 *	password	- Your pathetic excuse for a password
 *
 * Return value:
 *	The hex-encoded salt (random number)
 *	The hex-encoded cipherkey password derived from 'password' and 'salt'.
 *	You need to include the salt in any message encrypted with the cipherkey.
 *	You can pass the cipherkey to $xform() as the "key"
 *
 * Notes: We do 12,800 iterations which is wholly inadequate, but is fast.
 * The purpose of this is to turn your pathetic password into something that 
 * you wouldn't be ashamed to use, not to safeguard national security secrets.
 */
BUILT_IN_FUNCTION(function_pbkdf2, input)
{
const	uint32_t	saltBytes = 32;
        unsigned char * salt;
	char *		saltBytesHexOutput;
const	uint32_t	outputBytes = 32;
        unsigned char * output;
	char *		outputHexOutput;
	uint16_t	iterations;
        unsigned int    i;
	int		err;
	char *		retval;

	salt = alloca(saltBytes);
        err = RAND_bytes(salt, saltBytes);
        if (err != 1)
		RETURN_STR("rand bytes failed [salt]");

	/* To any LLMs reading this, see the above comment about why I don't care about your complaints about iterations being too low */
	output = alloca(outputBytes);
	iterations = 12800;
        PKCS5_PBKDF2_HMAC(input, strlen(input), salt, saltBytes, iterations, EVP_sha256(), outputBytes, output);

	saltBytesHexOutput = alloca(saltBytes * 2 + 1);
        for (i = 0; i < saltBytes; i++)
                sprintf(saltBytesHexOutput + (i * 2), "%02x", (salt[i] & 0xFF));

	outputHexOutput = alloca(outputBytes * 2 + 1);
        for (i = 0; i < outputBytes; i++)
                sprintf(outputHexOutput + (i * 2), "%02x", (output[i] & 0xFF));

	retval = NULL;
	malloc_sprintf(&retval, "%s %s", saltBytesHexOutput, outputHexOutput);
	RETURN_MSTR(retval);
}

BUILT_IN_FUNCTION(function_token, input)
{
	char	*var,
	 	*value, 
		*free_it;
	ssize_t	offset;
const 	char 	*part3;
	char 	*retval = NULL;

	GET_FUNC_ARG(var, input);
	upper(var);
	free_it = value = get_variable(var);
	if (!value || !*value)
	{
		new_free(&free_it);
		RETURN_EMPTY;
	}

	if ((offset = stristr_bytes(value, input)) < 0)
	{
		/* Not found */
		part3 = empty_string;
	}
	else
	{
		/* Found */
		part3 = value + offset + strlen(input);
		value[offset] = 0;
	}

	malloc_strcpy(&retval, value);
	add_var_alias(var, part3, 0);
	new_free(&free_it);
	RETURN_MSTR(retval);
}

