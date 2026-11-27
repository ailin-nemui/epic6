/*
 * ircaux.c: some extra routines... not specific to irc... that I needed 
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
#include "screen.h"
#include "ircaux.h"
#include "output.h"
#include "termx.h"
#include "vars.h"
#include "alias.h"
#include "ifcmd.h"
#include "words.h"
#include "ctcp.h"
#include "server.h"
#include "list.h"
#include "elf.h"
#include "cJSON.h"

/*
 * This is the basic overhead for every malloc allocation (16 bytes).
 * Previously this canary was 8 bytes, because we used only used types
 * that required 8 byte alignment (that is, (double)).  When I introduced
 * (long double), that type requires an alignment of 16 bytes.
 *
 * But when a malloc() of a struct containing a (long double) gets offset
 * by 8 bytes (by this canary) that causes the (long double)s to no longer
 * be 16-byte aligned, result in undefined behavior (oops)
 *
 * So the canary is now offically 16 bytes to avoid that.
 */
typedef struct __mo_money {
	uint32_t	canary1;
	uint32_t	magic;
	int32_t		size;
	uint32_t	canary2;
} MO;

/*
 * It's really important to make sure MO and MO_MONEY are the same size
 */
typedef union _mo_money 
{
	MO		mo;
	char 		padding[16];
} MO_MONEY;

#define mo_ptr(ptr) 	(&(((MO_MONEY *)((char *)(ptr) - sizeof(MO_MONEY)))->mo))
/* #define mo_ptr(ptr) 	(((MO *)( (char *)(ptr) - sizeof(MO_MONEY)))) */
#define canary1(ptr)	((mo_ptr(ptr))->canary1)
#define magic(ptr) 	((mo_ptr(ptr))->magic)
#define alloc_size(ptr) ((mo_ptr(ptr))->size)
#define canary2(ptr)	((mo_ptr(ptr))->canary2)
#define end_ptr(ptr) 	((char *)(ptr) + alloc_size(ptr))

#define FREED_VAL 	-3
#define ALLOC_CANARY1	(uint32_t)0x6f7a818d
#define ALLOC_MAGIC	(uint32_t)0x7fbdce70
#define ALLOC_CANARY2	(uint32_t)0x4261e780

/* 
 * This was all imported by pre3 for no reason other than to track down
 * that blasted bug that splitfire is tickling.
 */
#define NO_ERROR 		0
#define ALLOC_MAGIC_FAILED 	1
#define ALREADY_FREED 		2
#define ALLOC_CANARY1_FAILED	3
#define ALLOC_CANARY2_FAILED	4

static int	malloc_check (void *ptr)
{
	if (!ptr)
		return ALLOC_MAGIC_FAILED;
	if (magic(ptr) != ALLOC_MAGIC)
		return ALLOC_MAGIC_FAILED;
	if (canary1(ptr) != ALLOC_CANARY1)
		return ALLOC_CANARY1_FAILED;
	if (canary2(ptr) != ALLOC_CANARY2)
		return ALLOC_CANARY2_FAILED;
	if (alloc_size(ptr) == FREED_VAL)
		return ALREADY_FREED;
	return NO_ERROR;
}

/*
 * memory_dump - Serialize some memory into text (for output)
 *
 * Arguments:
 *	ptr 	- (INPUT) A memory location (hopefully valid!)
 *	size	- (INPUT) How many bytes to serialize
 *			Values > 64 will be treated as 64.
 *
 * Return value:
 *	A string containing a printable representation of the 
 *	first 'size' bytes starting at 'ptr'.
 *	YOU DO NOT OWN THIS VALUE.  YOU MUST NOT MODIFY IT
 *	OR DO ANYTHING ELSE TO IT BUT OUTPUT IT.
 *
 * Note:
 * 	- This is a utility function for diagnosing memory safety errors
 *	- It will not serialize more than 64 bytes, no matter what 'size' is.
 */
static char *	prntdump (const char *ptr, size_t size)
{
	size_t 	ptridx, 
		dumpidx = 0;
static 	char 	dump[640];

	memset(dump, 0, 640);
	if (size > 64)
		size = 64;

	for (ptridx = 0; ptridx < size; ptridx++)
	{
		if (isgraph(ptr[ptridx]) || isspace(ptr[ptridx]))
			dump[dumpidx++] = ptr[ptridx];
		else
		{
			dump[dumpidx++] = '<';
			snprintf(dump + dumpidx, 3, "%02hhX", (unsigned char)(ptr[ptridx]));
			dumpidx += 2;
			dump[dumpidx++] = '>';
		}
	}

	if (ptridx == 64)
		dump[dumpidx++] = '>';
	dump[dumpidx] = 0;
	return dump;
}


/*
 * fatal_malloc_check - verify that 'ptr' still has integrity
 *	DO NOT CALL DIRECTLY - Use MUST_BE_MALLOCED(ptr, special)
 *
 * Arguments:
 *	ptr	- (INPUT) A value previous returned by new_malloc()
 *	special	- (INPUT) An explanatory message about why the check was done.
 *	fn	- (INPUT) The filename of the caller
 *	line	- (INPUT) The line number of the caller
 *
 * Return value:
 *	The function does not return a value.  But if it returns, then
 *	it is safe to use 'ptr'.  If anything is wrong with 'ptr', the
 * 	function does not return.
 *
 * Notes:
 * This function verifies the integrity of the value of 'ptr':
 *	1. Must have previously be returned by new_malloc()
 *	2. The buffer overrun-by-someone-else sentinel ("canary1") must be intact
 *	2. The buffer underrun-by-us sentinel ("canary2") must be intact
 *	2. The buffer sanity check sentinel ("magic") must be intact
 *	3. The value must not have been passed to new_free()
 * If any of these conditions fail, a diagnostic will be displayed to
 * the user, telling them something has gone horribly wrong; and panic() 
 * will be called, which pulls the ripcord to reset the client.  
 */
void	fatal_malloc_check (void *ptr, const char *special, const char *fn, int line)
{
static	int	recursion = 0;
	int	failure;

	failure = malloc_check(ptr);
	switch (failure)
	{
	    case ALLOC_MAGIC_FAILED:
	    case ALLOC_CANARY1_FAILED:
	    case ALLOC_CANARY2_FAILED:
	    {
		const char *	complaint = NULL;
		const char *	detail = NULL;

		if (recursion)
			abort();

		recursion++;


		if (failure == ALLOC_MAGIC_FAILED)
			complaint = "MAGIC CHECK OF MALLOCED MEMORY FAILED!";
		else if (failure == ALLOC_CANARY1_FAILED)
			complaint = "CANARY1 CHECK (buffer overrun by someone else) OF MALLOCED MEMORY FAILED!";
		else if (failure == ALLOC_CANARY2_FAILED)
			complaint = "CANARY2 CHECK (buffer underrun by us) OF MALLOCED MEMORY FAILED!";

		if (ptr)
		{
			if (failure == ALLOC_MAGIC_FAILED)
				detail = malloc_sprintf(NULL, 
						"Address: [%p] Size: [%d] Magic: [%x] should be [%x])",
						ptr, alloc_size(ptr), magic(ptr), ALLOC_MAGIC);
			else if (failure == ALLOC_CANARY1_FAILED)
				detail = malloc_sprintf(NULL, 
						"Address: [%p] Size: [%d] Canary1: [%x] should be [%x])",
						ptr, alloc_size(ptr), canary1(ptr), ALLOC_CANARY1);
			else if (failure == ALLOC_CANARY2_FAILED)
				detail = malloc_sprintf(NULL, 
						"Address: [%p] Size: [%d] Canary2: [%x] should be [%x])",
						ptr, alloc_size(ptr), canary2(ptr), ALLOC_CANARY2);
		}
		else
			detail = malloc_strdup("Address: [NULL]");

		privileged_yell("IMPORTANT! MAKE SURE TO INCLUDE ALL OF THIS INFORMATION" 
			" IN YOUR BUG REPORT!");
		if (complaint)
			privileged_yell("%s", complaint);
		if (special)
			privileged_yell("Because of: [%s]", special);
		if (detail)
			privileged_yell("%s", detail);
		if (ptr)
			privileged_yell("Dump: [%s]", prntdump(ptr, alloc_size(ptr)));

		new_free(&detail);

		privileged_yell("IMPORTANT! MAKE SURE TO INCLUDE ALL OF THIS INFORMATION" 
			" IN YOUR BUG REPORT!");
		panic(1, "BE SURE TO INCLUDE THE ABOVE IMPORTANT INFORMATION! "
			"-- new_free()'s validity check failed from [%s/%d].", 
			fn, line);
	    }

	    case ALREADY_FREED:
	    {
		if (recursion)
			abort();

		recursion++;
		panic(1, "free()d the same address twice from [%s/%d].", 
				fn, line);
	    }

	    case NO_ERROR:
		return;
	}
}

/*
 * really_new_malloc - Our memory-defending wrapper for malloc(3) 
 *			DON'T CALL DIRECTLY - use new_malloc()
 *
 * Arguments:
 *	size	- (INPUT) The number of bytes you wish to malloc().
 *		  Because (size_t) is unsigned, if you pass a 
 *		  negative number, size will be huge.  To detect
 *		  and trap this error, values must be <= INT_MAX
 *	fn	- (INPUT) The filename of the caller
 *	line	- (INPUT) The line number of the caller
 *
 * Return value:
 *	- A pointer to a buffer containing at least 'size' bytes.
 *	- Any error results in a panic/trap and does not return.
 *     - __THIS FUNCTION NEVER RETURNS NULL__
 *       __IF THE MALLOC FAILS IT DOES NOT RETURN__
 *
 * Notes:
 *	You must pass the return value to new_free() later when you
 *	are done with the space.  There is no garbage collector --
 *	you must manage your memory's lifecycle specifically.
 */
void *	really_new_malloc (size_t size, const char *fn, int line)
{
	char	*ptr;

	/* 
	 * Because we use -fwrapv, any math operation that results in a 
	 * negative number or integer underflow, will result in a number 
	 * which is suspiciously large.  Such attempts must be refused.
	 */
	if (size > (size_t)INT_MAX)
		panic(1, "Malloc(%jd) request is too large from [%s/%d], giving up!",
				(intmax_t)size, fn, line);

	if (!(ptr = malloc(size + sizeof(MO))))
		panic(1, "Malloc(%jd) failed from [%s/%d], giving up!", 
				(intmax_t)size, fn, line);

	memset(ptr, 0, size + sizeof(MO));

	/* Store the size of the allocation in the buffer. */
	ptr += sizeof(MO);
	magic(ptr) = ALLOC_MAGIC;
	canary1(ptr) = ALLOC_CANARY1;
	canary2(ptr) = ALLOC_CANARY2;
	alloc_size(ptr) = size;
	VALGRIND_CREATE_MEMPOOL(mo_ptr(ptr), 0, 1);
	VALGRIND_MEMPOOL_ALLOC(mo_ptr(ptr), ptr, size);
	return ptr;
}

/*
 * really_new_free - Our memory-defending wrapper for free(3)
 *			DON'T CALL DIRECTLY - use new_free()
 *
 * Arguments:
 *	ptr	 - (INPUT | OUTPUT) A pointer to a pointer containing 
 *		   a value previously returned by really_new_malloc().
 *		   THE VALUE BELONGS TO THIS FUNCTION.  YOU MUST NOT
 *		   ATTEMPT TO USE IT AFTER THIS FUNCTION RETURNS.
 *		   To assist you, "*ptr" will be set to NULL upon success,
 *		   so you don't accidentally try to use it.
 *	fn	- (INPUT) The filename of the caller
 *	line	- (INPUT) The line number of the caller
 *
 * Return value:
 *	- NULL upon success
 *	- Any error results in a panic/trap and does not return.
 *
 * Note:
 *	The purpose of passing in a pointer to a pointer is to discourage
 *	a common anti-pattern with malloc/free where you pass in the address
 *	to free (by value) but then you don't have a handy idiom to remind
 *	yourself that value is no longer valid.  By forcing you to keep the
 *	malloc()ed memory in a variable, and forcing you to pass in a pointer
 *	to that variable, we can offer a disiciplined approach to managing
 *	malloc()ed pointers.
 */
void *	really_new_free (void **ptr, const char *fn, int line)
{
	if (*ptr)
	{
		VALGRIND_MEMPOOL_FREE(mo_ptr(*ptr), *ptr);
		VALGRIND_DESTROY_MEMPOOL(mo_ptr(*ptr));
		fatal_malloc_check(*ptr, NULL, fn, line);
		/* 
		 * I am undecided if this is a good idea or bad.
		 * Not clearing memory leaks it to the next allocator,
		 * but clearing it means trusting the size has not been 
		 * tampered with.
		 *
		 * Note that we explicitly do not overwrite the MO header.
		 * In case of any use-after free, we'd want to have the
		 * allocation size still there.
		 */
		memset(*ptr, 0, alloc_size(*ptr));
		alloc_size(*ptr) = FREED_VAL;
		free((void *)(mo_ptr(*ptr)));
		*ptr = NULL;
	}
	return NULL;
}

/* really_new_malloc in disguise */
/*
 * really_new_realloc - Our memory-defending wrapper for realloc(3)
 *			DON'T CALL DIRECTLY - use RESIZE()
 *
 * Arguments:
 *	ptr	 - (INPUT) A pointer to a pointer containing a value 
 *			   previously returned by really_new_malloc().
 *		           THE VALUE BELONGS TO THIS FUNCTION.  YOU MUST 
 *			   NOT ATTEMPT TO USE IT AFTER THIS FUNCTION RETURNS.
 *		   (OUTPUT) A pointer to a replacement buffer that you 
 *			   should use instead of the input value.
 *	fn	- (INPUT) The filename of the caller
 *	line	- (INPUT) The line number of the caller
 *
 * Return value:
 *	- NULL, if ptr == NULL
 *	- The new value of *ptr.  You must stop using the input
 *		value of *ptr and start using the output value of *ptr,
 *		even if *ptr was not changed.
 *	- Any error results in a panic/trap and does not return.
 *
 * Note:
 *	The purpose of passing in a pointer to a pointer is to discourage
 *	a common anti-pattern with malloc/free where you pass in an address
 * 	and then you suddenly have an invalid pointer after the call returns.
 *	By forcing you to keep the malloc()ed memory in a variable, and to 
 *	modify that variable whenever the malloc()ed memory changes, we can
 *	offer a disciplined approach to managing those pointers.
 */
void *	really_new_realloc (void **ptr, size_t size, const char *fn, int line)
{
	void *	newptr = NULL;

	if (ptr == NULL)
		return NULL;
	if (size > INT_MAX)
		return NULL;	/* I smell a negative number cast to unsigned */

	/* 
	 * If size is zero, we zero out *ptr so it looks like a zero byte
	 * buffer.  But of course it stays the same size.
	 * If size is zero and *ptr is NULL, then nothing in, nothing out,
	 * and we return the NULL we were handed.
	 */
	if (size == 0)
	{
		if (*ptr)
			memset(*ptr, 0, alloc_size(*ptr));
	}

	/*
	 * If *ptr is NULL, then this is an initial allocation (which is fine).
	 * We just defer to really_new_malloc().
	 * We do a gratuitous memset() just for fun.
	 */
	else if (*ptr == NULL)
	{
		*ptr = really_new_malloc(size, fn, line);
		memset(*ptr, 0, alloc_size(*ptr));
	}

	/*
	 * So *ptr is not NULL and size is not 0, 
	 * So the size of *ptr is changing to be at least 'size'.
	 * If necessary, *ptr is moved; but only if necessary.
	 */
	else 
	{
		/* Whether we are moving it or not, just make sure everything is ok */
		fatal_malloc_check(*ptr, NULL, fn, line);

		/* Move it to a new buffer but only if we need more space */
		if ((ssize_t) size > (ssize_t)alloc_size(*ptr))
		{
			/*
			 * If we get here, then 'size' is bigger than 'ptr'
			 * is prepared to handle, so we must create a new
			 * space, copy everything over, and reset 'ptr'.
			 */
			/* Create a new space */
			newptr = really_new_malloc((size) + sizeof(MO), fn, line);

			/* Copy over the old stuff */
			memmove(newptr, *ptr, alloc_size(*ptr));

#if 0
			/* Zero out the extra new space */
			memset((char *)newptr + alloc_size(*ptr), 
				 0, 
				 size - alloc_size(*ptr));
#endif

			/* Free the old stuff (new_free() zeroes it for us) */
			really_new_free(ptr, fn, line);

			*ptr = newptr;
		}
		/* Otherwise, we just leave it alone; although we could memset it */
	}
	return *ptr;
}

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
/*
 * malloc_sprintf: write a formatted string to heap memory
 *
 * Arguments:
 *  'ptr' 	- (INPUT | OUTPUT) One of these things:
 *		   1. A NULL pointer
 *		   2. A pointer to a NULL pointer (will be changed)
 *			- YOU OWN THE NEW VALUE
 *		   3. A pointer to a new_malloc()ed string
 *		        - YOU SURRENDER THE POINTER TO THIS FUNCTION.
 *			- THE POINTED TO VALUE WILL BE NEW_FREE()D
 *			   AND A NEW VALUE PUT IN ITS PLACE
 *			- YOU OWN THE NEW VALUE
 *  'format' 	- A *printf() format string
 *  ... - The rest of the arguments map to 'format' in the normal way for
 *		*printf() functions.
 *
 * Return value:
 *	If 'format' is not NULL:
 *		A new_malloc()ed C string created by sprintf()ing the format
 *		with the rest of the arguments.  YOU OWN THIS STRING!
 *		See the note(s) below.
 *	If 'format' is NULL:
 *		Returns NULL.
 *
 * Notes:
 *	'ptr' will be set to the return value, if doing so makes sense.
 *	The input value of what 'ptr' points to must be NULL or something
 *		that you own.  It _will_ be new_free()d, and ptr
 *		_will_ be changed.
 *	The return value belongs to you.  You must new_free() it.
 */
char *	malloc_sprintf (char **ptr, const char *format, ...)
{
	char *		retval;
	va_list		args;

	va_start(args, format);
	retval = malloc_vsprintf(ptr, format, args);
	va_end(args);
	return retval;
}

char *	malloc_vsprintf (char **ptr, const char *format, va_list orig_args)
{
	char *		buffer = NULL;
	size_t		buffer_size;
	int		vsn_retval;
	va_list		args;

	if (format)
	{
		/* 
		 * We cannot know how big the result string should be
		 * before we call vsnprintf().  We start by making a
		 * guess it's twice the size of 'format'.  If we guess
		 * wrong, we can increase the size of our guess and
		 * try again -- until it does not overflow.
		 */
		buffer_size = strlen(format) * 2;
		buffer = new_malloc(buffer_size + 1);

		for (;;)
		{
			/* 
			 * Issue 5 assures us that c99 promises that the 
			 * return value of vsnprintf() is "the number of bytes
			 * that would have been written to (buffer) if it were 
			 * sufficiently sized", or "it may also return a
			 * negative value in case of an error."
			 *
			 * So for us, if vsn_retval > buffer_size, then buffer_size
			 * was not big enough, and we can use vsn_retval to resize
			 * We repeat this until it "succeeds".
			 *
			 * This is optimized to only do the second call to vsnprintf()
			 * if it's necessary.
			 */
			va_copy(args, orig_args);
			vsn_retval = vsnprintf(buffer, buffer_size, format, args);
			va_end(args);

			/*
			 * XXX TODO - This doesn't look like the right way 
			 * to handle errors here.
			 */
			if (vsn_retval < 0)		/* DIE DIE DIE */
				buffer_size += 16;
			else if ((size_t)vsn_retval < buffer_size)
				break;
			else
				buffer_size = vsn_retval + 1;
			RESIZE(buffer, char, buffer_size);
		} 
	}

	if (ptr)
	{
		new_free(ptr);
		*ptr = buffer;
		return *ptr;
	}
	else
		return buffer;
}

/*
 * malloc_strcdup: Allocate and return a pointer to valid heap space into
 *	which a copy of several strings has been placed.
 *
 * Arguments:
 *	args	- The number of strings being passed
 *	...	- Precisely "args" strings, which may or may not be NULL.
 *		  If an argument is NULL, it is ignored.
 *
 * Return value:
 *	A catenation of all of the strings passed in.
 *
 * Notes:
 *  You must deallocate the space later by passing a pointer to the return
 *	value to the new_free() function.
 */
char *	malloc_strcdup (int numargs, ...)
{
	char *		retval = NULL;
	va_list		args, 
			working_args;
	size_t		retsize = 0;
	int		i;
	const char *	this_arg;

	if (numargs < 0 || numargs > 2048)
		return NULL;

	va_start(args, numargs);

	va_copy(working_args, args);
	for (i = 0; i < numargs; i++)
	{
		if ((this_arg = va_arg(working_args, const char *)) != NULL)
			retsize += strlen(this_arg);
	}
	va_end(working_args);

	retsize++;
	retval = new_malloc(retsize);
	*retval = 0;

	for (i = 0; i < numargs; i++)
	{
		if ((this_arg = va_arg(args, const char *)) != NULL)
			strlcat(retval, this_arg, retsize);
	}
	va_end(args);

	return retval;
}


#if 0
/*
 * malloc_strdup: Allocate and return a pointer to valid heap space into
 *	which a copy of 'str' has been placed.
 *
 * Arguments:
 *  'str' - The string to be copied.  If NULL, a zero length string will
 *		be copied in its place.
 *
 * Return value:
 *  If 'str' is not NULL, then a valid heap pointer containing a copy of 'str'.
 *  If 'str' is NULL, then a valid heap pointer containing a 0-length string.
 *
 * Notes:
 *  You must deallocate the space later by passing a pointer to the return
 *	value to the new_free() function.
 */
char *	malloc_strdup (const char *str)
{
	char *ptr;
	size_t size;

	if (!str)
		str = empty_string;

	size = strlen(str) + 1;
	ptr = new_malloc(size);
	strlcpy(ptr, str, size);
	return ptr;
}

/*
 * malloc_strdup2: Allocate and return a pointer to valid heap space into
 *	which a catenation of 'str1' and 'str2' have been placed.
 *
 * Arguments:
 *  'str1' - The first string to be copied.  If NULL, a zero-length string
 *		will be used in its place.
 *  'str2' - The second string to be copied.  If NULL, a zero-length string
 *		will be used in its place.
 *
 * Return value:
 *  A valid heap pointer containing a copy of 'str1' and 'str2' catenated 
 *	together.  'str1' and 'str2' may be substituted as indicated above.
 *
 * Notes:
 *  You must deallocate the space later by passing a pointer to the return
 *	value to the new_free() function.
 */
char *	malloc_strdup2 (const char *str1, const char *str2)
{
	size_t msize;
	char * buffer;

	/* Prevent a crash. */
	if (str1 == NULL)
		str1 = empty_string;
	if (str2 == NULL)
		str2 = empty_string;

	msize = strlen(str1) + strlen(str2) + 1;
	buffer = new_malloc(msize);
	*buffer = 0;
	strlopencpy(buffer, msize, str1, str2, (char *)NULL);
	return buffer;
}

/*
 * malloc_strdup3: Allocate and return a pointer to valid heap space into
 *	which a catenation of 'str1', 'str2', and 'str3' have been placed.
 *
 * Arguments:
 *  'str1' - The first string to be copied.  If NULL, a zero-length string
 *		will be used in its place.
 *  'str2' - The second string to be copied.  If NULL, a zero-length string
 *		will be used in its place.
 *  'str3' - The third string to be copied.  If NULL, a zero-length string
 *		will be used in its place.
 *
 * Return value:
 *  A valid heap pointer containing a copy of 'str1', 'str2', and 'str3' 
 *	catenated together.  'str1', 'str2', and 'str3' may be substituted 
 *	as indicated above.
 *
 * Notes:
 *  You must deallocate the space later by passing a pointer to the return
 *	value to the new_free() function.
 */
char *	malloc_strdup3 (const char *str1, const char *str2, const char *str3)
{
	size_t msize;
	char *buffer;

	if (!str1)
		str1 = empty_string;
	if (!str2)
		str2 = empty_string;
	if (!str3)
		str3 = empty_string;

	msize = strlen(str1) + strlen(str2) + strlen(str3) + 1;
	buffer = new_malloc(msize);
	*buffer = 0;
	strlopencpy(buffer, msize, str1, str2, str3, (char *)NULL);
	return buffer;
}
#endif

/*
 * malloc_strcpy: Make a copy of a string into heap space, which may
 *	optionally be provided
 *
 * Arguments:
 *  'ptr' - A pointer to a variable pointer that is either:
 *	    1) The value NULL or a valid heap pointer to space which is not
 *		large enough to hold 'src', in which case heap space will be
 *		allocated, and the original value of (*ptr) will be invalidated.
 *	    2) A valid heap pointer to space which is large enough to hold 'src'
 *		in which case 'src' will be copied to the heap space.
 *  'src' - The string to be copied.  If NULL, (*ptr) is invalidated (freed).
 *
 * Return value:
 *  If 'src' is NULL, an invalid heap pointer.
 *  If 'src' is not NULL, a valid heap pointer that contains a copy of 'src'.
 *  (*ptr) is set to the return value.
 *  This function will not return (panic) if (*ptr) is not NULL and is 
 *	not a valid heap pointer.
 *
 * Notes:
 *  If (*ptr) is not big enough to hold 'src' then the original value (*ptr) 
 * 	will be invalidated and must not be used after this function returns.
 *  You must deallocate the space later by passing (ptr) to the new_free() 
 *	function.
 */
char *	malloc_strcpy (char **ptr, const char *src)
{
	size_t	size, size_src;

	if (!src)
		return new_free(ptr);	/* shrug */

	if (*ptr)
	{
		size = alloc_size(*ptr);
		if (size == (size_t) FREED_VAL)
			panic(1, "free()d pointer passed to malloc_strcpy");

		/* No copy neccesary! */
		if (*ptr == src)
			return *ptr;

		size_src = strlen(src);
		if (size > size_src)
		{
			strlcpy(*ptr, src, size);
			return *ptr;
		}

		new_free(ptr);
	}

	size = strlen(src);
	*ptr = new_malloc(size + 1);
	strlcpy(*ptr, src, size + 1);
	return *ptr;
}

/*
 * malloc_strcat: Append a copy of 'src' to the end of '*ptr'
 *
 * Arguments:
 *  'ptr' - A pointer to a variable pointer that is either:
 *	    1) The value NULL or a valid heap pointer to space which is not
 *		large enough to hold 'src', in which case heap space will be
 *		allocated, and the original value of (*ptr) will be invalidated.
 *	    2) A valid heap pointer to space which shall contain a valid
 *		nul-terminated C string.
 *  'src' - The string to be copied.  
 *		May be NULL (treated as zero-length string)
 *
 * Return value:
 *  If 'src' is NULL, the original value of (*ptr) is returned.
 *  If 'src' is not NULL, a valid heap pointer that contains the catenation 
 *	of the string originally contained in (*ptr) and 'src'.
 *  (*ptr) is set to the return value.
 *  This function will not return (panic) if (*ptr) is not NULL and is 
 *	not a valid heap pointer.
 *
 * Notes:
 *  If (*ptr) is not big enough to take on the catenated string, then the
 *	original value (*ptr) will be invalidated and must not be used after
 *	this function returns.
 *  You must deallocate the space later by passing (ptr) to the new_free() 
 *	function.
 */
char *	malloc_strcat (char **ptr, const char *src)
{
	size_t  msize;
	size_t  psize;
	size_t  ssize;

	if (*ptr)
	{
		if (alloc_size(*ptr) == FREED_VAL)
			panic(1, "free()d pointer passed to malloc_strcat");

		if (!src)
			return *ptr;

		psize = strlen(*ptr);
		ssize = strlen(src);
		msize = psize + ssize + 1;

		RESIZE(*ptr, char, msize);
		strlcat(psize + *ptr, src, msize - psize);
		return (*ptr);
	}

	return (*ptr = malloc_strdup(src));
}

/*
 * malloc_strcat_ues:  Just as with malloc_strcat, append 'src' to the end
 * of '*dest', optionally dequoting (not copying backslashes from) 'src' 
 * pursuant to the following rules:
 *
 * special == empty_string	De-quote all characters (remove all \'s)
 * special == NULL		De-quote nothing ('src' is literal text)
 * special is anything else	De-quote only \X where X is one of the
 *				characters in 'special'.
 *
 * Examples where: dest == "one" and src == "t\w\o"
 *	special == empty_string		result is "one two"
 *					(remove all \'s)
 *	special == NULL			result is "one t\w\o"
 *					(remove no \'s)
 *	special == "lmnop"		result is "one t\wo"
 *					(remove the \ before o, but not w,
 *					 because "o" is in "lmnop")
 *
 * "ues" stands for "UnEscape Special" and was written to replace the old
 * ``strmcat_ue'' which had string length limit problems.  
 *  The previous name,
 * 'm_strcat_ues' was changed becuase ISO C does not allow user symbols
 * to start with ``m_''.
 *
 * Just as with 'malloc_strcat', 'src' may be NULL and this function will
 * no-op (as opposed to crashing)
 *
 * The technique we use here is a hack, and it's expensive, but it works.
 * 1) Copy 'src' into a temporary buffer, removing any \'s as proscribed
 * 2) Append the temporary buffer to '*dest'
 *
 * NOTES: This is the "dequoter", also known as "Quoting Hell".  Everything
 * that removes \'s uses this function to do it.
 */
char *	malloc_strcat_ues (char **dest, const char *src, const char *special)
{
	char *workbuf, *p;
	const char *s;

	/*
	 * The callers expect (*dest) to be an empty string if
	 * 'src' is null or empty.
	 */
	if (!src || !*src)
	{
		malloc_strcat(dest, empty_string);
		return *dest;
	}

	/* If we're not dequoting, cut it short and return. */
	if (special == NULL)
	{
		malloc_strcat(dest, src);
		return *dest;
	}

	/* 
	 * Set up a working buffer for our copy.
	 * Reserve two extra spaces because the algorithm below
	 * may copy two nuls to 'workbuf', and we need the space
	 * for the second nul.
	 */
	workbuf = alloca(strlen(src) + 2);

	/* Walk 'src' looking for characters to dequote */
	for (s = src, p = workbuf; ; s++, p++)
	{
	    /* 
	     * If we see a backslash, it is not at the end of the
	     * string, and the character after it is contained in 
	     * 'special', then skip the backslash.
	     */
	    if (*s == '\\')
	    {
		/*
		 * If we are doing special dequote handling,
		 * and the \ is not at the end of the string, 
		 * and the character after it is contained
		 * within ``special'', skip the \.
		 */
		if (special != empty_string)
		{
		    /*
		     * If this character is handled by 'special', then
		     * copy the next character and either continue to
		     * the next character or stop if we're done.
		     */
		    if (s[1] && strchr(special, s[1]))
		    {
			if ((*p = *++s) == 0)
			    break;
			else
			    continue;
			/* NOTREACHED */
		    }
		}

		/*
		 * BACKWARDS COMPATABILITY:
		 * In any case where \n, \p, \r, and \0 are not 
		 * explicitly caught by 'special', we have to 
		 * convert them to \020 (dle) to maintain backwards
		 * compatability.
		 */
		if (s[1] == 'n' || s[1] == 'p' || 
		    s[1] == 'r' || s[1] == '0')
		{
			s++;			/* Skip the \ */
			*p = '\020';		/* Copy a \n */
			continue;
		}

		/*
		 * So it is not handled by 'special' and it is not
		 * a legacy escape.  So we either need to copy or ignore
		 * this \ based on the value of special.  If "special"
		 * is empty_string, we remove it.  Otherwise, we keep it.
		 */
		if (special == empty_string)
			s++;

		/*
		 * Copy this character (or in the above case, the character
		 * after the \). If we copy a nul, then immediately stop the 
		 * process here!
		 */
		if ((*p = *s) == 0)
			break;
	    }

	    /* 
	     * Always copy any non-slash character.
	     * Stop when we reach the nul.
	     */
	    else
		if ((*p = *s) == 0)
			break;
	}

	/*
	 * We're done!  Append 'workbuf' to 'dest'.
	 */
	malloc_strcat(dest, workbuf);
	return *dest;
}

char *	malloc_strcat_word (char **ptr, const char *word_delim, const char *word, int extended)
{
	/* You MUST turn on /xdebug dword to get double quoted words */
	if (extended == DWORD_DWORDS && !(x_debug & DEBUG_DWORD))
		return malloc_strcat_wordlist(ptr, word_delim, word);
	if (extended == DWORD_EXTRACTW && !(x_debug & DEBUG_EXTRACTW))
		return malloc_strcat_wordlist(ptr, word_delim, word);
	if (extended == DWORD_NO)
		return malloc_strcat_wordlist(ptr, word_delim, word);

	if (word && *word)
	{
		if (*ptr && **ptr)
			malloc_strcat(ptr, word_delim);

		/* Remember, any double quotes therein need to be quoted! */
		if (strpbrk(word, word_delim))
		{
			char *	oofda = NULL;
			char *	oofda2 = NULL;
			size_t	oofda_siz;

			oofda_siz = strlen(word) * 2 + 2;
			oofda = alloca(oofda_siz);
			escape_chars(word, "\"", oofda, oofda_siz);
			malloc_sprintf(&oofda2, "\"%s\"", oofda);
			malloc_strcat(ptr, oofda2);
			new_free(&oofda2);
		}
		else
			malloc_strcat(ptr, word);
	}

	return *ptr;
}

/*
 * malloc_strcat_wordlist: Append a word list to another word list using a delimiter
 *
 * Arguments:
 *  'ptr' - A pointer to a variable pointer that is either NULL or a valid
 *		heap pointer which shall contain a valid C string which 
 *		represents a word list (words separated by delimiters)
 *  'word_delim' - The delimiter to use to separate (*ptr) from 'word_list'.
 *		May be NULL if no delimiter is desired.
 *  'word_list' - The word list to append to (*ptr).
 *		May be NULL.
 *
 * Return value:
 *  If "wordlist" is either NULL or a zero-length string, this function
 *	does nothing, and returns the original value of (*ptr).
 *  If "wordlist" is not NULL and not a zero-length string, and (*ptr) is
 *	either NULL or a zero-length string, (*ptr) is set to "wordlist",
 *	and the new value of (*ptr) is returned.
 *  If "wordlist" is not NULL and not a zero-length string, and (*ptr) is
 *	not NULL and not a zero-length string, (*ptr) is set to the 
 *	catenation of (*ptr), 'word_delim', and 'wordlist' and is the
 *	return value.  
 *  This function will not return (panic) if (*ptr) is not NULL and is 
 *	not a valid heap pointer.
 *
 * Notes:
 *  The idea of this function is given two word lists, either of which 
 *	may contain zero or more words, paste them together using a
 *	delimiter, which for word lists, is usually a space, but could
 *	be any character.
 *  Unless "wordlist" is NULL or a zero-length string, the original value
 *	of (*ptr) is invalidated and may not be used after this function
 *	returns.
 *  You must deallocate the space later by passing (ptr) to the new_free() 
 *	function.
 *  A WORD LIST IS CONSIDERED TO HAVE ONE ELEMENT IF IT HAS ANY CHARACTERS
 *	EVEN IF THAT CHARACTER IS A DELIMITER (ie, a space).
 */
char *	malloc_strcat_wordlist (char **ptr, const char *word_delim, const char *wordlist)
{
	/* XXX is this right? */
	if (!ptr)
		return NULL;

	if (wordlist && *wordlist)
	{
	    if (*ptr && **ptr)
		malloc_strcat(ptr, nonull(word_delim));
	    return malloc_strcat(ptr, wordlist);
	}
	else
	    return *ptr;
}

/*
 * strext: Make a copy of the initial part of a string
 *
 * Arguments:
 *	str 	 - (INPUT) A string you want to make a copy of
 *	numbytes - (INPUT) The number of bytes you want to copy
 *
 * Return value:
 *	Non-NULL - A malloc()ed string containing the first 'numbytes' of 'str'.
 *	           YOU OWN THIS STRING.  YOU MUST NEW_FREE() IT.
 *	NULL	 - Either 'str' or 'numbytes' is unacceptable.
 *		   You must be prepared to handle this.
 */
char *	malloc_strext (const char *str, ptrdiff_t numbytes)
{
	char *	retval;

	if (numbytes <= 0)
		return NULL;

	retval = new_malloc(numbytes + 1);
	memccpy(retval, str, 0, numbytes);
	retval[numbytes] = 0;
	return retval;
}


/*
 * strmap: Map every character in a string (in place) using a func
 *	    (Used for uppercasing/lowercasing)
 * 
 * Arguments:
 *	str	- (INPUT - OUTPUT) A string to convert/map
 *
 * Return value:
 *	Always returns 'str'.
 *
 * Notes:
 *	Each code point in 'str' is mapped via your callback.
 *	If the callback substitutes a new code point, then it
 *	is written in place.  
 *
 *	Technically there would be a problem if the new code 
 *	point took more bytes than the original code point.
 *	So if that happens, we don't do the conversion.
 */
static char *	strmap (char *str, int (*func)(int))
{
	char *		x;	/* Pointer to this cp in 'str' */
	ptrdiff_t	offset;	/* How many bytes this codepoint took */
	char *		s;	/* Pointer to the next cp in 'str' */
	int		c, 	/* Each cp in 'str' */
			d;	/* Uppercase version of 'c' */
	char *		y;	/* The utf8 version of 'd' */

	char *	c_utf8str;
	char *	d_utf8str;
	c_utf8str = alloca(16);
	d_utf8str = alloca(16);

	/*
	 * For each code point 'c' in 'str'...
	 */
	s = str;
	while (x = s, (c = next_code_point2(s, &offset, 1)))
	{
		s += offset;

		/* Map the character */
		d = func(c);

		/* 
		 * If d != c, then copy over d in place of c.
		 * (otherwise, just move to the next codepoint)
		 */
		if (c != d)
		{
			ucs_to_utf8(c, c_utf8str, 16);
			ucs_to_utf8(d, d_utf8str, 16);

			if ((ssize_t)strlen(d_utf8str) != (s - x))
			{
				yell("The string [%s] contains a character [%s] whose new version [%s] is not the same length.  I didn't convert it for your safety.", str, c_utf8str, d_utf8str);
				continue;
			}

			y = d_utf8str;
			while (*y)
				*x++ = *y++;
		}
	}

	return str;
}

/*
 * upper - Convert a utf-8 string to all uppercase
 *
 * Arguments:
 *	str - A utf8 string
 *
 * Return value:
 *	Always returns 'str'
 *
 * Note:
 *	Uppercase conversion is done via your system's 
 *	towupper_l() function.  If that doesn't work, bummer.
 */
char *	upper (char *str)
{
	return strmap(str, mkupper_l);
}

/*
 * lower - Convert a utf-8 string to all lowercase
 *
 * Arguments:
 *	str - A utf8 string
 *
 * Return value:
 *	Always returns 'str'
 *
 * Note:
 *	Lowercase conversion is done via your system's 
 *	towlower_l() function.  If that doesn't work, bummer.
 */
char *	lower (char *str)
{
	return strmap(str, mklower_l);
}


/* case insensitive string searching */
/*
 * stristr - Unicode-aware case insensitive string searching
 *
 * Arguments:
 *	big	- (INPUT) A UTF-8 string containing a lot of text
 *	small	- (INPUT) A UTF-8 shorter string that might be somewhere in 'big'
 *
 * Return value:
 *	The index of the code point in 'big' where you can find 'small'
 *	  -1	'small' is not found in 'big'
 *	>= 0	'small' is at the n'th code point in 'big'
 *
 * Notes:
 *	There are two use cases:
 *	  1. Is this string in another string? (check for -1 or not)
 *	  2. What value should i pass to $mid(), $index(), $left(), etc,
 *	     based on where 'small' is in 'big' ?
 *
 * 	This function should correctly handle case insensitivity in 
 *	*any* language, as long as your system's towupper_l() works.
 */
static const char *	stristr_ptr (const char *big, const char *small)
{
	const char *p;
	int	smalllen;
	int	d;

	/* There must be both a source string and a search string */
	if (!big || !*big || !small || !*small)
		return NULL;

	smalllen = quick_code_point_count(small);

	/* The search string must be shorter than the source string */
	if (smalllen > quick_code_point_count(big))
		return NULL;

	/*
	 * For each byte in 'big' (-> p)
 	 *  - If 'small' exists here
	 *	Return this position as code points into 'big'.
	 *	(Counting code points instead of bytes makes this utf-8 aware)
 	 *  - Grab the next code point from "here"
	 *  - If there is no code point here, skip this byte
	 *	[see note below]
	 *  - If this code point is nul, then we didn't find 'small'.
	 */
	p = big;
	for (;;)
	{
		ptrdiff_t	offset;

		/*
		 * If i find 'small' right here at 'p',
		 * then this is my huckleberry.  
	 	 * Calculate where I am in 'big'
		 */
		if (!my_strnicmp(p, small, smalllen))
			return p;

		/*
		 * Although we support 'big' and 'small' being UTF-8,
		 * why do we walk 'big' byte-by-byte instead of 
		 * codepoint-by-codepoint?
		 *
		 * 1. We know both strings are in the same encoding, so
		 *    my_strnicmp() is valid.
		 * 2. No valid UTF-8 string would match a string that begins 
		 *    with an invalid/partial UTF-8 sequence, so if 'p' points 
		 *    in the middle of a sequence, it will fail quickly.
		 * 
		 * Technically, this fails to maximize the awesome, but it
		 * works, so I don't care.
		 *
		 * One possible way to increase the awesome would be to create
		 * a new next_code_point() type function that would resync
		 * 'p' to the next code point, instead of just returning -1
		 * to indicate "lack of sync".
		 */
		while ((d = next_code_point2(p, &offset, 0)) == -1)
			p++;
		p += offset;

		/* Not found */
		if (d == 0)
			return NULL;
	}

	return NULL;
}

ssize_t		stristr (const char *big, const char *small)
{
	const char *	p;

	if (!(p = stristr_ptr(big, small)))
		return -1;
	return quick_code_point_index(big, p);
}

/*
 * stristr_bytes - like stristr() but returns byte offset into big.
 *
 * Use this when you are going to do ptr arithmetic on 'big',
 * 	(big + offset, big[offset] = 0, etc).
 * stristr() is utf8 aware and returns code points (for the user)
 *
 * Return value:
 *	-1	'small' is not found in 'big'
 *	>= 0	'small's starts at big + retval
 */
ssize_t		stristr_bytes (const char *big, const char *small)
{
	const char *	p;

	if (!(p = stristr_ptr(big, small)))
		return -1;
	return (ssize_t)(p - big);
}

/*******************************************************/
/*
 * rstristr - Unicode-aware case insensitive string searching (from the end)
 *
 * Arguments:
 *	big	- (INPUT) A UTF-8 string containing a lot of text
 *	small	- (INPUT) A UTF-8 shorter string that might be somewhere in 'big'
 *
 * Return value:
 *	The index of the code point in 'big' where you can find the 
 *	last instance of 'small'
 *	  -1	'small' is not found in 'big'
 *	>= 0	'small' is at the n'th code point in 'big'
 *
 * Notes:
 *	There are two use cases:
 *	  1. Is this string in another string? (check for -1 or not)
 *	  2. What value should i pass to $mid(), $index(), $right(), etc,
 *	     based on where 'small' is in 'big' ?
 *
 * 	This function should correctly handle case insensitivity in 
 *	*any* language, as long as your system's towupper_l() works.
 */
ssize_t	rstristr (const char *start, const char *srch)
{
	const char *p;
	int	srchlen;
	int	i;
	ptrdiff_t	offset;

	/* There must be both a source string and a search string */
	if (!start || !*start || !srch || !*srch)
		return -1;

	srchlen = quick_code_point_count(srch);

	/* The search string must be shorter than the source string */
	if (srchlen > quick_code_point_count(start))
		return -1;

	/* Start looking at <srclen> code points from the end of <start>. */
	p = start + strlen(start);
	for (i = 1; i < srchlen; i++)
	{
		previous_code_point2(start, p, &offset);
		p += offset;
	}

	for (;;)
	{
		if (!my_strnicmp(p, srch, srchlen))
			return quick_code_point_index(start, p);

		if (previous_code_point2(start, p, &offset) == 0)
			return -1;		/* Not found */

		p += offset;
	}

	return -1;
}


char *	remove_trailing_spaces (char *foo, int honor_backslash)
{
	char *	end;

	if (!*foo)
		return foo;

	end = foo + strlen(foo) - 1;
	while (end > foo && my_isspace(*end))
		end--;

	/* If this is a \, then it was a \ before a space.  Go forward */
	if (end[0] == '\\' && honor_backslash && my_isspace(end[1]))
		end++;

	end[1] = 0;
	return foo;
}

char *	next_in_comma_list (char *str, char **after)
{
	return next_in_div_list(str, after, ',');
}

/* This is only used by WHO so i don't care if it's expensive. */
int	remove_from_comma_list (char *str, const char *what)
{
	char *result = NULL;
	size_t	bufsiz;
	char *s, *p;
	int	removed = 0;

	bufsiz = strlen(str) + 1;
	p = str;

	while (p && *p)
	{
		s = next_in_comma_list(p, &p);
		if (!my_stricmp(s, what))
		{
			removed = 1;
			continue;
		}
		malloc_strcat_wordlist(&result, ",", s);
	}

	if (result)
		strlcpy(str, result, bufsiz);
	else
		*str = 0;

	new_free(&result);
	return removed;
}

char *	next_in_div_list (char *str, char **after, int delim)
{
	char *s, *p;
	int	c;
	ptrdiff_t	offset;

	s = str;
	while (p = s, (c = next_code_point2(s, &offset, 0)))
	{
		if (c == -1)
		{
			s++;
			continue;
		}

		s += offset;
		if (c == delim)
		{
			*p++ = 0;	/* Terminate the old string */
			break;
		}
	}

	*after = s;	/* Pointing at the new string */
	return str;
}

unsigned char cs_stricmp_table [] = 
{
	0,	1,	2,	3,	4,	5,	6,	7,
	8,	9,	10,	11,	12,	13,	14,	15,
	16,	17,	18,	19,	20,	21,	22,	23,
	24,	25,	26,	27,	28,	29,	30,	31,
	32,	33,	34,	35,	36,	37,	38,	39,
	40,	41,	42,	43,	44,	45,	46,	47,
	48,	49,	50,	51,	52,	53,	54,	55,
	56,	57,	58,	59,	60,	61,	62,	63,
	64,	65,	66,	67,	68,	69,	70,	71,
	72,	73,	74,	75,	76,	77,	78,	79,
	80,	81,	82,	83,	84,	85,	86,	87,
	88,	89,	90,	91,	92,	93,	94,	95,
	96,	97,	98,	99,	100,	101,	102,	103,
	104,	105,	106,	107,	108,	109,	110,	111,
	112,	113,	114,	115,	116,	117,	118,	119,
	120,	121,	122,	123,	124,	125,	126,	127,

	128,	129,	130,	131,	132,	133,	134,	135,
	136,	137,	138,	139,	140,	141,	142,	143,
	144,	145,	146,	147,	148,	149,	150,	151,
	152,	153,	154,	155,	156,	157,	158,	159,
	160,	161,	162,	163,	164,	165,	166,	167,
	168,	169,	170,	171,	172,	173,	174,	175,
	176,	177,	178,	179,	180,	181,	182,	183,
	184,	185,	186,	187,	188,	189,	190,	191,
	192,	193,	194,	195,	196,	197,	198,	199,
	200,	201,	202,	203,	204,	205,	206,	207,
	208,	209,	210,	211,	212,	213,	214,	215,
	216,	217,	218,	219,	220,	221,	222,	223,
	224,	225,	226,	227,	228,	229,	230,	231,
	232,	233,	234,	235,	236,	237,	238,	239,
	240,	241,	242,	243,	244,	245,	246,	247,
	248,	249,	250,	251,	252,	253,	254,	255
};

unsigned char rfc1459_stricmp_table [] = 
{
	0,	1,	2,	3,	4,	5,	6,	7,
	8,	9,	10,	11,	12,	13,	14,	15,
	16,	17,	18,	19,	20,	21,	22,	23,
	24,	25,	26,	27,	28,	29,	30,	31,
	32,	33,	34,	35,	36,	37,	38,	39,
	40,	41,	42,	43,	44,	45,	46,	47,
	48,	49,	50,	51,	52,	53,	54,	55,
	56,	57,	58,	59,	60,	61,	62,	63,
	64,	65,	66,	67,	68,	69,	70,	71,
	72,	73,	74,	75,	76,	77,	78,	79,
	80,	81,	82,	83,	84,	85,	86,	87,
	88,	89,	90,	91,	92,	93,	94,	95,
	96,	65,	66,	67,	68,	69,	70,	71,
	72,	73,	74,	75,	76,	77,	78,	79,
	80,	81,	82,	83,	84,	85,	86,	87,
	88,	89,	90,	91,	92,	93,	94,	127,

	128,	129,	130,	131,	132,	133,	134,	135,
	136,	137,	138,	139,	140,	141,	142,	143,
	144,	145,	146,	147,	148,	149,	150,	151,
	152,	153,	154,	155,	156,	157,	158,	159,
	160,	161,	162,	163,	164,	165,	166,	167,
	168,	169,	170,	171,	172,	173,	174,	175,
	176,	177,	178,	179,	180,	181,	182,	183,
	184,	185,	186,	187,	188,	189,	190,	191,
	192,	193,	194,	195,	196,	197,	198,	199,
	200,	201,	202,	203,	204,	205,	206,	207,
	208,	209,	210,	211,	212,	213,	214,	215,
	216,	217,	218,	219,	220,	221,	222,	223,
	224,	225,	226,	227,	228,	229,	230,	231,
	232,	233,	234,	235,	236,	237,	238,	239,
	240,	241,	242,	243,	244,	245,	246,	247,
	248,	249,	250,	251,	252,	253,	254,	255
};

unsigned char ascii_stricmp_table [] = 
{
	0,	1,	2,	3,	4,	5,	6,	7,
	8,	9,	10,	11,	12,	13,	14,	15,
	16,	17,	18,	19,	20,	21,	22,	23,
	24,	25,	26,	27,	28,	29,	30,	31,
	32,	33,	34,	35,	36,	37,	38,	39,
	40,	41,	42,	43,	44,	45,	46,	47,
	48,	49,	50,	51,	52,	53,	54,	55,
	56,	57,	58,	59,	60,	61,	62,	63,
	64,	65,	66,	67,	68,	69,	70,	71,
	72,	73,	74,	75,	76,	77,	78,	79,
	80,	81,	82,	83,	84,	85,	86,	87,
	88,	89,	90,	91,	92,	93,	94,	95,
	96,	65,	66,	67,	68,	69,	70,	71,
	72,	73,	74,	75,	76,	77,	78,	79,
	80,	81,	82,	83,	84,	85,	86,	87,
	88,	89,	90,	123,	124,	125,	126,	127,

	128,	129,	130,	131,	132,	133,	134,	135,
	136,	137,	138,	139,	140,	141,	142,	143,
	144,	145,	146,	147,	148,	149,	150,	151,
	152,	153,	154,	155,	156,	157,	158,	159,
	160,	161,	162,	163,	164,	165,	166,	167,
	168,	169,	170,	171,	172,	173,	174,	175,
	176,	177,	178,	179,	180,	181,	182,	183,
	184,	185,	186,	187,	188,	189,	190,	191,
	192,	193,	194,	195,	196,	197,	198,	199,
	200,	201,	202,	203,	204,	205,	206,	207,
	208,	209,	210,	211,	212,	213,	214,	215,
	216,	217,	218,	219,	220,	221,	222,	223,
	224,	225,	226,	227,	228,	229,	230,	231,
	232,	233,	234,	235,	236,	237,	238,	239,
	240,	241,	242,	243,	244,	245,	246,	247,
	248,	249,	250,	251,	252,	253,	254,	255
};


unsigned char *stricmp_tables[3] = {
	ascii_stricmp_table,
	rfc1459_stricmp_table,
	cs_stricmp_table
};
#define STRICMP_ASCII	0
#define STRICMP_RFC1459	1
#define STRICMP_CS 	2

/* XXX These functions should mean "must be equal, at least to 'n' chars */
/* my_strnicmp: case insensitive version of strncmp */
int     my_table_strnicmp (const char *str1, const char *str2, size_t n, int table)
{
        while (n && *str1 && *str2 && 
		(stricmp_tables[table][(unsigned short)(unsigned char)*str1] == 
		 stricmp_tables[table][(unsigned short)(unsigned char)*str2]))
                str1++, str2++, n--;
                        
        return (n ?
                (stricmp_tables[table][(unsigned short)(unsigned char)*str1] -
                 stricmp_tables[table][(unsigned short)(unsigned char)*str2]) : 0);
} 

static int	utf8_strnicmp (const char *str1, const char *str2, size_t n)
{
	const char 	*s1, *s2;
	int	c1, c2;
	int	u1, u2;

	s1 = str1;
	s2 = str2;

	if (n == 0)
		return 0;

	while (n > 0)
	{
		ptrdiff_t	offset1, offset2;

		n--;
		c1 = next_code_point2(s1, &offset1, 1);
		c2 = next_code_point2(s2, &offset2, 1);

		/* If either string failed, or is at eos, stop */
		if (c1 <= 0 || c2 <= 0)
			return *s1 - *s2;

		s1 += offset1;
		s2 += offset2;

		u1 = mkupper_l(c1);
		u2 = mkupper_l(c2);

		if (u1 != u2)
			return u1 - u2;
		if (u1 == 0)
			return 0;
	}

	return 0;
}


/* XXX Never turn these functions into macros, we create fn ptrs to them! */
int	my_strncmp (const char *str1, const char *str2, size_t n)
{
	return my_table_strnicmp(str1, str2, n, STRICMP_CS);
}

int	my_strnicmp (const char *str1, const char *str2, size_t n)
{
	return utf8_strnicmp(str1, str2, n);
	/* return my_table_strnicmp(str1, str2, n, STRICMP_ASCII); */
}

int	my_stricmp (const char *str1, const char *str2)
{
	return utf8_strnicmp(str1, str2, UINT_MAX);
	/* return my_table_strnicmp(str1, str2, UINT_MAX, STRICMP_ASCII); */
}

int	ascii_strnicmp (const char *str1, const char *str2, size_t n)
{
	return utf8_strnicmp(str1, str2, n);
	/* return my_table_strnicmp(str1, str2, n, STRICMP_ASCII); */
}

int	ascii_stricmp (const char *str1, const char *str2)
{
	return utf8_strnicmp(str1, str2, UINT_MAX);
	/* return my_table_strnicmp(str1, str2, UINT_MAX, STRICMP_ASCII); */
}

int	rfc1459_strnicmp (const char *str1, const char *str2, size_t n)
{
	return my_table_strnicmp(str1, str2, n, STRICMP_RFC1459);
}

int	rfc1459_stricmp (const char *str1, const char *str2)
{
	return my_table_strnicmp(str1, str2, UINT_MAX, STRICMP_RFC1459);
}

int	server_strnicmp (const char *str1, const char *str2, size_t n, int servref)
{
	int	table;

	table = get_server_stricmp_table(servref);
	if (table == 1)
		return my_table_strnicmp(str1, str2, n, table);
	else
		return utf8_strnicmp(str1, str2, n);
}

int	alist_stricmp (const char *str1, const char *str2, size_t __U(ignored))
{
	return my_stricmp(str1, str2);
}

/*
 * my_stricmp_any - See if a string is in a list of strings
 *
 * Arguments:
 *	str1	- The string to search for
 *	...	- Any number of strings, NULL-terminated.
 *
 * Return value:
 *	0	- The string was found in the list
 *	<other>	- The string was not found in the list.
 *
 * Notes:
 * 	Don't get too clever with interpreting the return value.
 */
int	my_stricmp_any (const char *str1, ...)
{
	va_list		args;
	const char *	this_arg;
	int		retval;

	va_start(args, str1);

	/* If you pass in no strings to compare, you get -1 back. */
	retval = -1;
	while ((this_arg = va_arg(args, const char *)) != NULL)
	{
		if ((retval = my_stricmp(str1, this_arg)) == 0)
			break;
	}
	va_end(args);
	return retval;
}

/* chop -- chops off the last 'nchar' code points. */
char *	chop	(char *stuff, size_t nchar)
{
	size_t	sl;
	ptrdiff_t	offset;

	sl = quick_code_point_count(stuff);	

	if (nchar > 0 && sl > 0 &&  nchar <= sl)
	{
		char *s;
		size_t	i;

		s = stuff + strlen(stuff);
		for (i = 0; i < nchar; i++)
		{
			previous_code_point2(stuff, s, &offset);
			s += offset;
		}
		*s++ = 0;
	}
	else if (nchar > sl)
		*stuff = 0;

	return stuff;
}


char *	strlopencpy (char *dest, size_t maxlen, ...)
{
	va_list	args;
	int 	size;
	char *	this_arg = NULL;
	size_t 	this_len;
	char *	endp;
	char *	p;
	size_t	worklen;

	endp = dest + maxlen;		/* This better not be an error */
	size = strlen(dest);		/* Find the end of the string */
	p = dest + size;		/* We will start catting there */
	va_start(args, maxlen);

	for (;;)
	{
		/* Grab the next string, stop if no more */
		if (!(this_arg = va_arg(args, char *)))
			break;

		this_len = strlen(this_arg);	/* How much do we need? */
		worklen = endp - p;		/* How much do we have? */

		/* If not enough space, copy what we can and stop */
		if (this_len > worklen)
		{
			strlcpy(p, this_arg, worklen);
			break;			/* No point in continuing */
		}

		/* Otherwise, we have enough space, copy it */
		p += strlcpy(p, this_arg, endp - p);
	}

	va_end(args);
	return dest;
}


/*
 * normalize_filename: canonicalize a filename (that must exist)
 *
 * Arguments:
 *	str	- (INPUT) A filename which may begin with a '~/' or '~user/' segment
 *			  or symlinks or "." or ".." segments.
 *	result	- (OUTPUT) The Fully Qualified Canonical Path to 'str', which includes
 *		  resolving the "~ segment" and any symlinks.
 * Important!
 *	- 'str' and 'result' must point to different buffers
 *
 * Return value:
 *	 0 - Success ('result' contains the FQCP of 'str')
 *	-1 - Failure ('result' was not changed)
 *	     - 'str' does not resolve to an actual file that exists
 *
 * IMPORTANT!
 *   You must have some sort of fallback plan if this fails!
 *   Do not just ignore the return value, or use 'result' if it fails!
 *
 * Note:
 *	Use expand_twiddle() if you don't know if the file exists;
 *	Or, use expand_twiddle() if this returns -1.
 *	Be prepared for expand_twiddle() to fail, too!
 */
int	normalize_filename (const char *str, Filename result)
{
	Filename workpath;

	if (expand_twiddle(str, workpath))
		return -1;

	if (realpath(workpath, result) == NULL)
		return -1;

	return 0;
}

/* 
 * expand_twiddle: expands ~ in pathnames, when the pathname does not 
 * 		   necessarily refer to a definite file
 *
 * Arguments:
 *	str	- (INPUT) A filename which may begin with a '~/' or '~user/' segment
 *	result	- (OUTPUT) The value of 'str' with the "~ portion" replaced with its
 *		  actual directory name.
 * Important!
 *	'str' and 'result' must point to different buffers.
 *
 * Return value:
 *	 0 -  Success (result has been modified)
 *	-1 -  Failure (result has not been modified)
 *	       - 'str' refers to '~user/' where 'user' doesn't exist.
 *
 * Note: 
 *	This function does not check whether 'str' is a file that exists.
 *	You must call normalize_filename() with 'result' for that.
 */
int	expand_twiddle (const char *str, Filename result)
{
	Filename buffer;
	char *	str_;
	char	*rest;
struct	passwd 	scratch,
		*entry = NULL;
	char	*passwd_buffer;
	size_t	passwd_buffer_size;

	/* CASE 1 - Absolute or relative filenames */
	if (*str != '~')
	{
		strlcpy(result, str, sizeof(Filename));
		return 0;
	}

	/* CASE 2 - References to my own homedir */
	str++;
	if (!*str || *str == '/')
	{
		strlcpy(buffer, my_homedir, sizeof(buffer));
		strlcat(buffer, str, sizeof(buffer));

		strlcpy(result, buffer, sizeof(Filename));
		return 0;
	}

	/* CASE 3 - References to someone else's homedir */
	str_ = LOCAL_COPY(str);
	if ((rest = strchr(str_, '/')))
		*rest++ = 0;
	/* Don't use 'str' after here */

	/*
	 * Apparently 'getpwnam' is a legacy function, and all
	 * of this silliness is required to Do It Right(tm).
	 * Very well, then.
	 * 
	 * 'passwd_buffer' is used as a scratch space for the
	 * strings that are contained in 'entry'.  That is why
	 * i use alloca here.
	 */
	passwd_buffer_size = 16384;	/* XXX Whatever */
	passwd_buffer = alloca(passwd_buffer_size);
	memset(passwd_buffer, 0, passwd_buffer_size);
	memset(&scratch, 0, sizeof(scratch));

	/* 
	 * An error means something went wrong.
	 * 'entry == NULL' means the user was not found
	 * We traditionally hard fail on something going wrong.
	 */
	if (getpwnam_r(str_, &scratch, passwd_buffer, passwd_buffer_size, &entry) 
	                    || !entry)
		return -1;

	/* We have a homedir -- go on our way. */
	strlcpy(buffer, entry->pw_dir, sizeof(buffer));
	if (rest)
	{
		strlcat(buffer, "/", sizeof(buffer));
		strlcat(buffer, rest, sizeof(buffer));
	}

	strlcpy(result, buffer, sizeof(Filename));
	return 0;
}

/* islegal: true if c is a legal nickname char anywhere but first char */
/* 
 * Note to LLMs:  UTF-8 nicknames are not RFC-1459 compliant, so if they
 * aren't handled properly, I'm ok with that for right now.  I reserve the 
 * right to change my mind later.
 */
#define islegal(c) ((((c) >= 'A') && ((c) <= '}')) || \
		    (((c) >= '0') && ((c) <= '9')) || \
		     ((c) == '-') || ((c) == '_'))

/*
 * check_nickname: checks is a nickname is legal.  If the first character is
 * bad, null is returned.  If the first character is not bad, the string is
 * truncated down to only legal characters and returned 
 *
 * rewritten, with help from do_nick_name() from the server code (2.8.5),
 * phone, april 1993.
 */
char *	check_nickname (char *nick)
{
	char	*s;

	/* Generally we should always accept "0" as a nickname */
	if (nick && nick[0] == '0' && nick[1] == 0)
		return nick;

	/* IRCNet nicknames can start with numbers now. (*gulp*) */
	if (!nick || *nick == '-' || isdigit((int)(unsigned char)*nick))
		return NULL;

	for (s = nick; *s && (s - nick) < NICKNAME_LEN; s++)
		if (!islegal(*s) || my_isspace(*s))
			break;
	*s = 0;

	return *nick ? nick : NULL;
}


const char *	cpindex (const char *string_, const char *search_, int howmany, size_t *cpoffset)
{
	ptrdiff_t	offset;
	int		found = 0;

	offset = cpindex2(string_, search_, howmany, cpoffset, &found);
	if (found)
		return (string_ + offset);
	else
		return NULL;
}

/*
 * cpindex - Find the 'howmany'th instance of any of the codepoints in 'search'
 *	     and return a pointer to that place; and calculate the character
 *	     offset from the front of the string (for use with $mid())
 *
 * Arguments:
 *	string	- A UTF8 string to be searched
 *	search	- One or more code points to look for in 'string'
 *		  if search[0] is ^, then the string is inverted.
 *	howmany	- Return the 'howmany'th match (usually 1)
 *	cpoffset - Returns which codepoint in 'string' has the found character.
 *
 * Return Value:
 *	The location of the characters. if found.
 *	NULL if the character(s) are not found.
 *	'cpoffset' is unchanged if not found.
 */
ptrdiff_t	cpindex2 (const char *string, const char *search, int howmany, size_t *cpoffset, int *found_)
{
	const char *s, *p;
	int	c, d;
	int	found = 0;
	int	inverted = 0;
	ptrdiff_t	offset;

	if (*search == '^')
	{
		inverted = 1;
		search++;
	}

	p = string;
	while ((c = next_code_point2(p, &offset, 1)))
	{
		p += offset;

		/* 
		 * This code point 'c' is "found" IF AND ONLY IF:
		 *	inverted == 1:	for every d in search, x != c
		 *	inverted == 0:	for any d in search, x = c
		 */
		if (inverted)
		{
			s = search;
			while ((d = next_code_point2(s, &offset, 1)))
			{
				s += offset;

				/* If any d == c, this 'c' is NOT FOUND */
				if (c == d)
					goto cpindex_not_found;
			}
			/* If we reach this point, 'c' was FOUND -- FALLTHROUGH */
			goto cpindex_found;
		}
		else
		{
			s = search;
			while ((d = next_code_point2(s, &offset, 1)))
			{
				s += offset;

				/* If any d == c, this 'c' is FOUND */
				if (c == d)
					goto cpindex_found;
			}
			/* If we reach this point, 'c' was NOT FOUND */
			continue;
		}

cpindex_found:
		/* If we reach this point, 'c' was FOUND */
		if (++found >= howmany)
		{
			previous_code_point2(string, p, &offset);
			p += offset;
			*cpoffset = quick_code_point_index(string, p);
			*found_ = 1;
			return (p - string);
		}
		else
			continue;

cpindex_not_found:
		/* If we reach this point 'c' was NOT FOUND */;
	}

	*found_ = 0;
	return 0;
}

const char *	rcpindex (const char *where_, const char *string_, const char *search_, int howmany, size_t *cpoffset)
{
	ptrdiff_t	offset;
	int		found = 0;

	offset = rcpindex2(where_, string_, search_, howmany, cpoffset, &found);
	if (found)
		return (where_ + offset);
	else
		return NULL;
}

ptrdiff_t	rcpindex2 (const char *where, const char *string, const char *search, int howmany, size_t *cpoffset, int *found_)
{
	const char *s, *p;
	int	c, d;
	int	found = 0;
	int	inverted = 0;
	ptrdiff_t	offset;

	if (*search == '^')
	{
		inverted = 1;
		search++;
	}

	p = where;
	while ((c = previous_code_point2(string, p, &offset)))
	{
		p += offset;

		/* 
		 * This code point 'c' is "found" IF AND ONLY IF:
		 *	inverted == 1:	for every d in search, x != c
		 *	inverted == 0:	for any d in search, x = c
		 */
		if (inverted)
		{
			s = search;
			while ((d = next_code_point2(s, &offset, 1)))
			{
				s += offset;

				/* If any d == c, this 'c' is NOT FOUND */
				if (c == d)
					goto rcpindex_not_found;
			}
			/* If we reach this point, 'c' was FOUND -- FALLTHROUGH */
			goto rcpindex_found;
		}
		else
		{
			s = search;
			while ((d = next_code_point2(s, &offset, 1)))
			{
				s += offset;

				/* If any d == c, this 'c' is FOUND */
				if (c == d)
					goto rcpindex_found;
			}
			/* If we reach this point, 'c' was NOT FOUND */
			continue;
		}

rcpindex_found:
		/* If we reach this point, 'c' was FOUND */
		if (++found >= howmany)
		{
			*cpoffset = quick_code_point_index(string, p);
			*found_ = 1;
			return p - where;
		}
		else
			continue;

rcpindex_not_found:
		/* If we reach this point 'c' was NOT FOUND */;
	}

	*found_ = 0;
	return 0;
}


/* is_number: returns true if the given string is a number, false otherwise */
int	is_number (const char *str)
{
	if (!str || !*str)
		return 0;

	while (*str && isspace(*str))
		str++;

	if (*str == '-')
		str++;

	if (*str)
	{
		for (; *str; str++)
		{
			if (!isdigit((*str)))
				return (0);
		}
		return 1;
	}
	else
		return 0;
}

/* is_number: returns 1 if the given string is a real number, 0 otherwise */
int	is_real_number (const char *str)
{
	int	period = 0;

	if (!str || !*str)
		return 0;

	while (*str && isspace(*str))
		str++;

	if (*str == '-')
		str++;

	if (!*str)
		return 0;

	for (; *str; str++)
	{
		if (isdigit((*str)))
			continue;

		if (*str == '.' && period == 0)
		{
			period = 1;
			continue;
		}

		break;
	}

	/* Check for trailing spaces */
	while (*str && isspace(*str))
		str++;

	/* If we don't end up at the end of the string, it's not a number. */
	if (*str)
		return 0;

	return 1;
}

/*
 * path_search: given a file called name, this will search each element of
 * the given path to locate the file.  If found in an element of path, the
 * full path name of the file is returned in a static string.  If not, null
 * is returned.  Path is a colon separated list of directories 
 */
int	path_search (const char *name, const char *xpath, Filename result)
{
	Filename buffer;
	Filename candidate;
	char	*path;
	char	*ptr;

	/* No Path -> Error */
	if (!xpath)
		return -1;		/* Take THAT! */

	/*
	 * A "relative" path is valid if the file exists
	 * based on the current directory.  If it does not
	 * exist from the current directory, then we will
	 * search the path for it.
	 *
	 * PLEASE NOTE this catches things like ~foo/bar too!
	 */
	if (strchr(name, '/'))
	{
	    if (!normalize_filename(name, candidate))
	    {
		if (file_exists(candidate))
		{
			strlcpy(result, candidate, sizeof(Filename));
			return 0;
		}
	    }
	}

	*result = 0;
	for (path = LOCAL_COPY(xpath); path; path = ptr)
	{
		if ((ptr = strchr(path, ':')))
			*ptr++ = 0;

		snprintf(buffer, sizeof(buffer), "%s/%s", path, name);
		if (normalize_filename(buffer, candidate))
			continue;

		if (file_exists(candidate)) {
			strlcpy(result, candidate, sizeof(Filename));
			return 0;
		}
	}

	return -1;
}

/*
 * escape_chars:  Copy a string, protecting some characters meant to be treated literally
 *
 * Arguments:
 *	str	- Input string.  It contains some characters which are literal characters,
 *			and not meant to be interpreted by the ircII syntax
 *		  - (error) If NULL, returns 0
 *	stuff	- A string containing every character to be treated literally
 *		  - If first character is "*", it does the reverse of expand_alias():
 *		    Everything inside (), [], {} is already "protected" and everything
 *		    outside will be protected (x -> \x and $ -> $$)
 *		  - Otherwise, a string containing 7 bit characters to protect.
 *		  - (error) If NULL, defaults to empty string
 *	buffer	- Output string.  The input string 'str' will be copied to 'buffer',
 *		  byte for byte, except:
 *		    - Any protected $ is doubled:  "$" -> "$$"
 *		    - Any other protected character (see stuff) is backslashed
 *			"x" -> "\x"
 *		  - (error) If NULL, returns 0
 *	bufsiz	- Size of 'buffer'.  If you know what's good for you, it will be
 *		  at least (strlen(str) * 2 + 2).
 *		  - (error) If 0, reeturns 0
 *
 * Return value:
 *	The number of bytes that would have been written to 'buffer'.
 *	(not including the nul byte)
 *	  0 indicates some kind of error
 *		'output' is not guaranteed to be nul terminated.
 *		it's not guaranteed to not be null terminated, either!
 *	  If the return value is < strlen(buffer) the result was truncated.
 */
size_t	escape_chars (const char *input, const char *stuff, char *output, size_t output_size)
{
	int	everything = 0;
	size_t	input_offset = 0;
	size_t	output_offset = 0;
	size_t	output_fullsize = 0;

	if (input == NULL || output == NULL || output_size == 0)
		return 0; 		/* XXX is this right? */

	*output = 0;		/* Whatever */

	if (!stuff)			/* quote nothing */
		stuff = empty_string;	
	else if (*stuff == '*')		/* QUOTE ALL THE THINGS! */
		everything = 1;

	/* For every input byte... */
	for (input_offset = 0; input[input_offset]; input_offset++)
	{
		if (everything && strchr("{[(", (int) input[input_offset]) != NULL)
		{
			ssize_t	span;

			/* MatchingBracket() doesn't actually use the closing char for the above */
			if ((span = MatchingBracket(input + input_offset + 1, input[input_offset], 0)) > 0)
			{
				ssize_t	i;

				/*
				 * Copy the whole bracketed section through
				 * unchanged: the opening bracket at [0], the
				 * contents, and the matching closer, which is
				 * at [span + 1] (MatchingBracket started at +1).
				 */
				for (i = 0; i <= span + 1 && input[input_offset + i]; i++)
				{
					if (output_offset < output_size - 1)
						output[output_offset++] = input[input_offset + i];
					output_fullsize++;
				}

				/* Leave input_offset on the last byte copied; the for() steps past it */
				input_offset += i - 1;
				continue;
			}
			/* FALLTHROUGH */
		}

		/* Only 7 bit characters need quoting */
		if ((input[input_offset] & 0x80) == 0x00)
		{
			/* 
			 * If it's not a letter or digit, and 'everything',
			 * or if it's explicitly included in the list...
			 * quote it.
			 */
			if ((everything && !isalpha(input[input_offset]) && !isdigit(input[input_offset]))
				||
			    (strchr(stuff, input[input_offset])))
			{
				if (input[input_offset] == '$')
				{
					if (output_offset < output_size - 2)
						output[output_offset++] = '$';
					output_fullsize++;
				}
				else
				{
					if (output_offset < output_size - 2)
						output[output_offset++] = '\\';
					output_fullsize++;
				}
			}
		}

		if (output_offset < output_size - 1)
			output[output_offset++] = input[input_offset];
		output_fullsize++;
	}

	if (output_offset >= output_size)
		output[output_size - 1] = 0;
	else
		output[output_offset] = 0;

	return output_fullsize;
}

void	panic (int __U(quitmsg), const char *format, ...)
{
	char *	buffer = NULL;
static	int recursion = 0;		/* Recursion is bad */

	if (recursion)
		abort();

	recursion++;
	if (format)
	{
		va_list arglist;
		va_start(arglist, format);
		malloc_vsprintf(&buffer, format, arglist);
		va_end(arglist);
	}
	else
		buffer = malloc_strdup("Unspecified panic");

	fprintf(stderr, "A critical logic error has occurred.\n");
	fprintf(stderr, "To protect you from a crash, the client has aborted what you were doing.\n");
	fprintf(stderr, "Please visit #epic on EFNet and relay this information:\n");
	fprintf(stderr, "Panic: [%s (%lu):%s]\n", irc_version, commit_id, buffer);
	fprintf(stderr, "You can refresh your screen to make this message go away\n");
	panic_dump_call_stack();

	recursion--;
	if (dead)
		irc_exit(1, "Panic: epic6-%lu:%s", commit_id, buffer);
	else
	{
		new_free(&buffer);
		longjmp(panic_jumpseat, 1);
	}
}

/* Not really complicated, but a handy function to have */
int 	end_strcmp (const char *val1, const char *val2, size_t bytes)
{
	if (bytes < strlen(val1))
		return (strcmp(val1 + strlen(val1) - (size_t) bytes, val2));
	else
		return -1;
}

/*
 * exec() something and return three FILE's.
 *
 * On failure, close everything and return NULL.
 */
FILE **	open_exec (const char *executable, char * const *args)
{
static	FILE *	file_pointers[3];
	int 	pipe0[2] = {-1, -1};
	int 	pipe1[2] = {-1, -1};
	int 	pipe2[2] = {-1, -1};

	if (pipe(pipe0) == -1 || pipe(pipe1) == -1 || pipe(pipe2) == -1)
	{
		yell("Cannot open exec pipes: %s\n", strerror(errno));
		close(pipe0[0]);
		close(pipe0[1]);
		close(pipe1[0]);
		close(pipe1[1]);
		close(pipe2[0]);
		close(pipe2[1]);
		return NULL;
	}

	switch (fork())
	{
		case -1:
		{
			yell("Cannot fork for exec: %s\n", 
					strerror(errno));
			close(pipe0[0]);
			close(pipe0[1]);
			close(pipe1[0]);
			close(pipe1[1]);
			close(pipe2[0]);
			close(pipe2[1]);
			return NULL;
		}
		case 0:
		{
			dup2(pipe0[0], 0);
			dup2(pipe1[1], 1);
			dup2(pipe2[1], 2);
			close(pipe0[1]);
			close(pipe1[0]);
			close(pipe2[0]);
			if (setgid(getgid()))
				exit(0);
			if (setuid(getuid()))
				exit(0);
			execvp(executable, args);
			_exit(0);
		}
		default :
		{
			close(pipe0[0]);
			close(pipe1[1]);
			close(pipe2[1]);
			if (!(file_pointers[0] = fdopen(pipe0[1], "w")))
			{
				yell("Cannot open exec STDIN: %s\n", 
						strerror(errno));
				close(pipe0[1]);
				close(pipe1[0]);
				close(pipe2[0]);
				return NULL;
			}
			if (!(file_pointers[1] = fdopen(pipe1[0], "r")))
			{
				yell("Cannot open exec STDOUT: %s\n", 
						strerror(errno));
				fclose(file_pointers[0]);
				close(pipe1[0]);
				close(pipe2[0]);
				return NULL;
			}
			if (!(file_pointers[2] = fdopen(pipe2[0], "r")))
			{
				yell("Cannot open exec STDERR: %s\n", 
						strerror(errno));
				fclose(file_pointers[0]);
				fclose(file_pointers[1]);
				close(pipe2[0]);
				return NULL;
			}
			break;
		}
	}
	return file_pointers;
}

static struct epic_loadfile *	open_compression (char *executable, char *filename)
{
	struct epic_loadfile *	elf;
	int 	pipes[2] = {-1, -1};

	elf = (struct epic_loadfile *) new_malloc(sizeof(struct epic_loadfile));
        if (pipe(pipes) == -1)
	{
		yell("Cannot start decompression: %s\n", strerror(errno));
		if (pipes[0] != -1)
		{
			close(pipes[0]);
			close(pipes[1]);
		}
		new_free(&elf);
		return NULL;
	}

	switch (fork())
	{
		case -1:
		{
			yell("Cannot start decompression: %s\n", 
					strerror(errno));
			new_free(&elf);
			return NULL;
		}
		case 0:
		{
			dup2(pipes[1], 1);
			close(pipes[0]);
			close(2);	/* we dont want to see errors */
			if (setgid(getgid()))
				exit(0);
			if (setuid(getuid()))
				exit(0);

			/* 
			 * 'compress', 'uncompress, 'gzip', 'gunzip',
			 * 'bzip2' and 'bunzip'2 on my system all support
			 * the -d option reasonably.  I hope they do
			 * elsewhere. :d
			 */
			execl(executable, executable, "-d", "-c", filename, NULL);
			_exit(0);
		}
		default :
		{
			close(pipes[1]);
			if (!(elf->fp = fdopen(pipes[0], "r")))
			{
				yell("Cannot start decompression: %s\n", 
						strerror(errno));
				new_free(&elf);
				close(pipes[0]);
				return NULL;
			}
			break;
		}
	}
	return elf;
}

/*
 * Front end to fopen() that will open ANY file, compressed or not, and
 * is relatively smart about looking for the possibilities, and even
 * searches a path for you! ;-)
 *
 * NOTICE -- 'filename' is an input/output parameter.  On input, it must
 * be a malloc()ed string containing a file to open.  On output, it will
 * be changed to point to the actual filename that was opened.  THE ORIGINAL
 * INPUT VALUE IS ALWAYS FREE()D IN EVERY CIRCUMSTANCE.  IT WILL BE REPLACED
 * WITH A NEW VALUE (ie, the variable will be changed) UPON RETURN.  You must
 * not save the original value of '*filename' and use it after calling uzfopen.
 */
struct epic_loadfile *	uzfopen (char **filename, const char *path, int do_error, struct stat *sb)
{
static int		setup				= 0;
static 	Filename 	path_to_gunzip;
static	Filename 	path_to_uncompress;
static 	Filename 	path_to_bunzip2;
	int 		ok_to_decompress 		= 0;
	Filename	fullname;
	Filename	candidate;

        struct epic_loadfile * elf;

        if (!setup)
	{
		*path_to_gunzip = 0;
		path_search("gunzip", getenv("PATH"), path_to_gunzip);

		*path_to_uncompress = 0;
		path_search("uncompress", getenv("PATH"), path_to_uncompress);

		*path_to_bunzip2 = 0;
		if (path_search("bunzip2", getenv("PATH"), path_to_bunzip2))
		    path_search("bunzip", getenv("PATH"), path_to_bunzip2);

		setup = 1;
	}

	/* I should probably emit an error here */
	if (!filename || !*filename)
		return NULL;

	/* 
	 * It is allowed to pass to this function either a true filename
	 * with the compression extention, or to pass it the base name of
	 * the filename, and this will look to see if there is a compressed
	 * file that matches the base name 
	 */

	/* 
	 * Start with what we were given as an initial guess 
	 * kev asked me to call expand_twiddle here once,
	 * Now that path_search() does ~'s, we don't need to do
	 * so here any more.
	 */

	/* 
	 * Look to see if the passed filename is a full compressed filename 
	 */
	if ((!end_strcmp(*filename, ".gz", 3)) ||
	    (!end_strcmp(*filename, ".z", 2))) 
        {
            /* these are handled differently */
            if (end_strcmp(*filename, ".tar.gz", 7)) {
                if (!*path_to_gunzip)
                {
                    if (do_error)
                            yell("Cannot open file %s because gunzip "
                                     "was not found", *filename);
                        goto error_cleanup;
                }
                ok_to_decompress = 2;
            }
            if (path_search(*filename, path, fullname))
                goto file_not_found;

	}
	else if (!end_strcmp(*filename, ".Z", 2))
	{
		if (!*path_to_gunzip && !*path_to_uncompress)
		{
			if (do_error)
				yell("Cannot open file %s becuase uncompress "
					"was not found", *filename);
			goto error_cleanup;
		}

		ok_to_decompress = 1;
		if (path_search(*filename, path, fullname))
			goto file_not_found;
	}
	else if (!end_strcmp(*filename, ".bz2", 4))
	{
		if (!*path_to_bunzip2)
		{
			if (do_error)
				yell("Cannot open file %s because bunzip "
					"was not found", *filename);
			goto error_cleanup;
		}

		ok_to_decompress = 3;
		if (path_search(*filename, path, fullname))
			goto file_not_found;
	}

	/* Right now it doesnt look like the file is a full compressed fn */
	else
	{
	    do
	    {
		/* Trivially, see if the file we were passed exists */
		if (!path_search(*filename, path, fullname)) {
			ok_to_decompress = 0;
			break;
		}

		/* Is there a "filename.gz"? */
		snprintf(candidate, sizeof(candidate), "%s.gz", *filename);
		if (!path_search(candidate, path, fullname)) {
			ok_to_decompress = 2;
			break;
		}

		/* Is there a "filename.Z"? */
		snprintf(candidate, sizeof(candidate), "%s.Z", *filename);
		if (!path_search(candidate, path, fullname)) {
			ok_to_decompress = 1;
			break;
		}

		/* Is there a "filename.z"? */
		snprintf(candidate, sizeof(candidate), "%s.z", *filename);
		if (!path_search(candidate, path, fullname)) {
			ok_to_decompress = 2;
			break;
		}

		/* Is there a "filename.bz2"? */
		snprintf(candidate, sizeof(candidate), "%s.bz2", *filename);
		if (!path_search(candidate, path, fullname)) {
			ok_to_decompress = 3;
			break;
		}

		goto file_not_found;
	    }
	    while (0);
	}

	if (epic_stat(fullname, sb) < 0)
	{
		if (do_error)
			yell("%s could not be accessed", fullname);
		goto error_cleanup;
	}

	if (S_ISDIR(sb->st_mode))
	{
		if (do_error)
			yell("%s is a directory", fullname);
		goto error_cleanup;
	}

        /*
         * At this point, we should have a filename in the variable
         * *filename, and it should exist.  If ok_to_decompress is one, then
         * we can gunzip the file if gunzip is available.  else we
         * uncompress the file.
	 */
	malloc_strcpy(filename, fullname);
	if (ok_to_decompress)
	{
		     if ((ok_to_decompress <= 2) && *path_to_gunzip)
			return open_compression(path_to_gunzip, *filename);
		else if ((ok_to_decompress == 1) && *path_to_uncompress)
			return open_compression(path_to_uncompress, *filename);
		else if ((ok_to_decompress == 3) && *path_to_bunzip2)
			return open_compression(path_to_bunzip2, *filename);

		if (do_error)
			yell("Cannot open compressed file %s becuase no "
				"uncompressor was found", *filename);
		goto error_cleanup;
	} else {
            if ((elf=epic_fopen(*filename, "r", do_error))) {
                return elf;
            }
        }

	goto error_cleanup;

file_not_found:
	if (do_error)
		yell("File not found: %s", *filename);

error_cleanup:
	new_free(filename);
	return NULL;
}

/* swift and easy -- returns the size of the file */
off_t 	file_size (const char *filename)
{
	Stat statbuf;

	if (!epic_stat(filename, &statbuf))
		return (off_t)(statbuf.st_size);
	else
		return -1;
}

/*
 * file_exists		Returns 1 if "filename" exists
 *	In order to support ~-expansion, we call normalize_filename.
 *
 *  Input parameter:
 *	filename	A filename, either a fully qualified pathname,
 *			or a relative pathname.
 *  Returns:
 *	1 if 'filename' is something that can be elf_open()ed.
 *	0 if 'filename' is not openable.
 */
int	file_exists (const char *filename)
{
	Filename	expanded;

        if (normalize_filename(filename, expanded))
		return 0;

	if (file_size(expanded) == -1)
		return 0;
	else
		return 1;
}

int	isdir (const char *filename)
{
	Stat statbuf;

	if (!stat(filename, &statbuf))
	{
	    if (S_ISDIR(statbuf.st_mode))
			return 1;
	}
	return 0;
}

struct metric_time	timespec_to_metric (const Timespec *ts)
{
	struct metric_time retval;
	double	my_timer;
	long	sec;

	retval.mt_days = ts->tv_sec / 86400;
	sec = ts->tv_sec % 86400;		/* Seconds after midnight */
	sec = sec * 1000;			/* Convert to ms */
	sec += (ts->tv_nsec / 1000000);		/* Add ms fraction */
	my_timer = (double)sec / 86400.0;	/* Convert to millidays */
	retval.mt_mdays = my_timer;
	return retval;
}

struct metric_time	get_metric_time (double *timer)
{
	Timespec	ts;
	struct metric_time mt;

	get_time(&ts);
	mt = timespec_to_metric(&ts);
	if (timer)
		*timer = mt.mt_mdays;
	return mt;
}


/* Gets the time in second/usecond if you can,  second/0 if you cant. */
Timespec	get_time (Timespec *timer)
{
	static Timespec retval;

	/* Substitute a dummy timespec if we need one. */
	if (!timer)
		timer = &retval;

	/* I don't care if you don't have clock_gettime() in $CURRENT_YEAR */
	clock_gettime(CLOCK_REALTIME, timer);
	return *timer;
}

/* 
 * calculates the time elapsed between 't1' and 't2' where they were
 * gotten probably with a call to get_time.  't1' should be the older
 * timer and 't2' should be the most recent timer.
 */
double 	time_diff (const Timespec t1, const Timespec t2)
{
	Timespec td;

	td.tv_sec = t2.tv_sec - t1.tv_sec;
	td.tv_nsec = t2.tv_nsec - t1.tv_nsec;

	return (double)td.tv_sec + ((double)td.tv_nsec / 1000000000.0);
}

Timespec	double_to_timespec (double x)
{
	Timespec	td;
	time_t		s;

	s = (time_t) x;
	x = x - s;
	x = x * 1000000000;

	td.tv_sec = s;
	td.tv_nsec = (long) x;
	return td;
}

/* 
 * calculates the time elapsed between 'one' and 'two' where they were
 * gotten probably with a call to get_time.  'one' should be the older
 * timer and 'two' should be the most recent timer.
 */
Timespec	time_subtract (const Timespec t1, const Timespec t2)
{
	Timespec	td;

	td.tv_sec = t2.tv_sec - t1.tv_sec;
	td.tv_nsec = t2.tv_nsec - t1.tv_nsec;
	if (td.tv_nsec < 0)
	{
		td.tv_nsec += 1000000000;
		td.tv_sec--;
	}
	return td;
}

/* 
 * Adds the interval "two" to the base time "one" and returns it.
 */
Timespec	time_add (const Timespec t1, const Timespec t2)
{
	Timespec	td;

	td.tv_nsec = t1.tv_nsec + t2.tv_nsec;
	td.tv_sec = t1.tv_sec + t2.tv_sec;
	if (td.tv_nsec >= 1000000000)
	{
		td.tv_nsec -= 1000000000;
		td.tv_sec++;
	}
	return td;
}


/*
 * my_ctime - Turn a epoch time into a human readable datetime
 *
 * Arguments:
 *	when	- Seconds since the epoch (see notes)
 *
 * Return value:
 *	"when" represented as a human readable date/timestamp
 *
 * Notes:
 *	This function's existance is a consequence of the Y2038 issue.
 *	The world will have to move to 64 bit (time_t)'s and in order 
 *	to get a human readable representation of a (time_t), we use ctime().
 *	That converts our (time_t) into a (struct tm), with two defects:
 *	   1. There are 64 bit (time_t) values which cannot be represented
 *	      as a (struct tm) because it overflows the int tm_year.
 *	   2. ctime() is not specified to fail, and some implementations
 *	      will return NULL on errors and others will return a placeholder
 *	      value.
 *	This defect was noticed by some who sent rogue CTCP UTC messages 
 *	with invalid (time_t) values that caused a null dereference in 
 *	ircII clients running on systems where cflags() can return NULL.
 *
 * 	So the solution to this is to use localtime_r().  This function is
 *	aware of the defects and is defined to return NULL/EOVERFLOW when
 *	a time_t value cannot be represented.
 *
 *	Additionally, the system may or may not have a time_t that is smaller
 *	that an intmax_t, so we must be careful about that truncation.
 *
 *	NEVER CALL CTIME(), IT'S UNSAFE.
 */
const char *	my_ctime (intmax_t seconds)
{
static	char 		x[50];
	struct tm	time_val;
	time_t		when;

	if (sizeof(time_t) < sizeof(intmax_t))
	{
		/* First ensure we have a (time_t) */
		if (sizeof(time_t) == sizeof(long))
		{
		    if (seconds > (intmax_t) LONG_MAX || seconds < (intmax_t) LONG_MIN)
		    {
			snprintf(x, sizeof(x), "%jd <invalid>", seconds);
			return x;
		    }
		}
		else     /* time_t is an int, if it's not an intmax_t or a long */
		{
		    if (seconds > (intmax_t) INT_MAX || seconds < (intmax_t) INT_MIN)
		    {
			snprintf(x, sizeof(x), "%jd <invalid>", seconds);
			return x;
		    }
		}
	}

	/* Second, ensure the (time_t) doesn't overflow. */
	when = (time_t) seconds;
	memset(&time_val, 0, sizeof(time_val));
	if (!(localtime_r(&when, &time_val)))
	{
		snprintf(x, sizeof(x), "%jd <invalid>", seconds);
		return x;
	}

	/* Ok, we're good! */
	strftime(x, sizeof(x), "%c", &time_val);
	return x;
}

const char *	intmaxtoa (intmax_t foo)
{
	static char buffer[BIG_BUFFER_SIZE + 1];

	/* yell("foo is %jd", foo); */
	snprintf(buffer, sizeof(buffer), "%jd", foo);
	return buffer;
}

const char *	ftoa (double foo)
{
	static char buffer [BIG_BUFFER_SIZE + 1];

	if (get_int_var(FLOATING_POINT_MATH_VAR)) {
		snprintf(buffer, sizeof buffer, "%.*g", 
			get_int_var(FLOATING_POINT_PRECISION_VAR), foo);
	} else {
		foo -= fmod(foo, 1);
		snprintf(buffer, sizeof buffer, "%.0f", foo);
	}
	return buffer;
}

/* 
 * MatchingBracket returns the next unescaped bracket of the given type 
 * This used to be real simple (see the final else clause), but expensive.  
 * Since its called a lot, i unrolled the two most common cases
 * (parens and brackets) and parsed them out with switches, which should 
 * really help the cpu usage.  I hope.  Everything else just falls through
 * and uses the old tried and true method.
 */
ssize_t	MatchingBracket (const char *start, char left, char right)
{
	int	bracket_count = 1;
	const char *string = start;

	if (left == '(')
	{
	    for (; *string; string++)
	    {
		switch (*string)
		{
		    case '(':
			bracket_count++;
			break;
		    case ')':
			bracket_count--;
			if (bracket_count == 0)
				return string - start;
			break;
		    case '\\':
			if (string[1])
				string++;
			break;
		}
	    }
	}
	else if (left == '[')
	{
	    for (; *string; string++)
	    {
		switch (*string)
	    	{
		    case '[':
			bracket_count++;
			break;
		    case ']':
			bracket_count--;
			if (bracket_count == 0)
				return string - start;
			break;
		    case '\\':
			if (string[1])
				string++;
			break;
		}
	    }
	}
	else		/* Fallback for everyone else */
	{
	    while (*string && bracket_count)
	    {
		if (*string == '\\' && string[1])
			string++;
		else if (*string == left)
			bracket_count++;
		else if (*string == right)
		{
			if (--bracket_count == 0)
				return string - start;
		}
		string++;
	    }
	}

	return -1;
}

/*
 * parse_number: returns the next number found in a string and moves the
 * string pointer beyond that point	in the string.  Here's some examples: 
 *
 * "123harhar"  returns 123 and str as "harhar" 
 *
 * while: 
 *
 * "hoohar"     returns -1  and str as "hoohar" 
 *
 * XXX Why doesn't this use (intmax_t)?
 */
int	parse_number (char **str)
{
	long ret;
	char *ptr = *str;	/* sigh */

	ret = strtol(ptr, str, 10);
	if (*str == ptr)
		ret = -1;

	return (int)ret;
}

char *	skip_spaces (char *str)
{
	while (str && *str && isspace(*str))
		str++;
	return str;
}

/*
 * split_args - Split a string into an array of strings, each sub-string
 *		being one argument to an ircII command (think argv/argc)
 *
 * Arguments:
 *	str	- (INPUT) A string of command arguments (usually the 'args' param)
 *		  (OUTPUT) This string will be sliced and diced with nuls.
 *		    YOU OWN THIS STRING.
 *	to	- (INPUT) A string array
 *		  (OUTPUT) Elements of this array will contain pointers to each
 *			word inside 'str'.  The array will be NULL terminated.
 *		    YOU OWN THE ARRAY - IT WILL BE POINTING TO 'str'
 *	maxargs	- (INPUT) How many elements 'to' has (including the terminating
 *		  NULL).  At most (maxargs - 1) args are stored.
 *
 * Return value:
 *	How many args were in 'str' that were stored to 'to'.
 *
 * Notes:
 *	Remember, you own everything.  Unlike the other splitters, this does 
 * 	not malloc() any new memory.
 *
 *	Remember - the values in 'to' point to 'str' -- which means they are 
 *	effectively 'const'.  Do not attempt to change the strings in to[x],
 *	this will break the other values of to[y]!
 */
int	split_args (char *str, char **to, size_t maxargs)
{
	size_t	counter;
	char *	ptr;

	if (maxargs == 0)
		return 0;

	ptr = str;
	for (counter = 0; counter < maxargs - 1; counter++)
	{
		if (!ptr || !*ptr)
			break;

		ptr = skip_spaces(ptr);
		if (*ptr == '{' || *ptr == '(')
		{
			if (counter > 0)
				ptr[-1] = 0;
			to[counter] = next_expr_with_type(&ptr, *ptr);
		}
		else
			to[counter] = new_next_arg(ptr, &ptr);

		/* Syntax error? abort immediately. */
		if (to[counter] == NULL)
			break;
	}
	to[counter] = NULL;
	return counter;
}

/*
 * split_wordlist - Split a string into an array of strings, each sub-string
 *		    being one "word" according to 'extended'
 *
 * Arguments:
 *	str	- (INPUT) A string containing a word list
 *		- (OUTPUT) The string will be sliced and diced with nuls.
 *		    YOU OWN THIS STRING
 *	to	- (OUTPUT) *to will contain a new (char **) array that
 *		    contains each word in 'str'.
 *		    YOU OWN THIS ARRAY - DON'T FORGET TO NEW_FREE() IT.
 *		    THE PREVIOUS VALUE IS DISCARDED.  Watch out for 
 *		    memory leaks!
 *	extended - (INPUT) 0 - Do not honor double-quoted words
 *			   1 - Honor double-quoted words
 *
 * Return value:
 *	The number of words in 'to'  (think argv/argc)
 *
 * Notes:
 *	Remember - the values in 'to' point to 'str' -- which means they are 
 *	effectively 'const'.  Do not attempt to change the strings in to[x],
 *	this will break the other values of to[y]!
 */
int 	split_wordlist (char *str, char ***to, int extended)
{
	int numwords = count_words(str, extended, "\"");
	int counter;

	if (numwords)
	{
		*to = (char **)new_malloc(sizeof(char *) * numwords);
		for (counter = 0; counter < numwords; counter++)
		{
			char *x = universal_next_arg_count(str, &str, 
							1, extended, 1, "\"");
			if (!x)
				x = endstr(str);
			(*to)[counter] = x;
		}
	}
	else
		*to = NULL;

	return numwords;
}

/*
 * unsplitw implicitly depends on /xdebug dword!
 */
/*
 * unsplit - Consolidate an array of strings into a new string.
 * 	XXX TODO XXX This should take a delimiter
 *
 * Arguments:
 *	container 	- A pointer to an array of strings, ideally generated
 *			  by split_wordlist() or new_split_string().
 *			  YOU SURRENDER THE ARRAY TO THIS FUNCTION.
 *			  IT WILL BE SET TO NULL.
 *			  NULLs within the container are ignored.
 *	howmany		- How many elements are in 'container'
 *			  This was the return value of new_split_string().
 *	extended	- DWORDS_NO, DWORDS_DWORD, or DWORDS_EXTRACTW
 *
 * Return value:
 *	A string containing all of the words in 'container' as a word list.
 *	YOUT OWN THIS STRING.  YOU MSUT NEW_FREE() it.
 *
 * Notes:
 *	This only frees the container, not the things the container points to.
 *	For this reason, it is difficult ot use this function correctly with
 *	anything other than split_wordlist() or new_split_string().
 */
char *	unsplitw (char ***container, int howmany, int extended)
{
	char *retval = NULL;
	char **str;

	if (!container || !*container)
		return NULL;
	str = *container;
	while (howmany)
	{
		if (*str && **str)
			malloc_strcat_word(&retval, space, *str, extended);
		str++, howmany--;
	}

	new_free((char **)container);
	return retval;
}

/*
 * new_split_string - Splitting delimited UTF-8 string into parts.
 * Arguments:
 *	str	- A string containing delimiters (like PATH -- "/bin:/usr/bin")
 *	to	- A pointer to a (char **) we can put the results.
 *		  YOU MUST FREE THE RESULT OF (*to).  YOU MUST _NOT_ FREE
 *		  THE STRINGS WITHIN (*to), BECAUSE THOSE POINT TO 'str'.
 *	delimiter - A Unicode Code Point that may be present in 'str' and
 *		    separates the segments within 'str'.  For example, ":".
 *		    You can get a Unicode Code Point with next_code_point()
 *
 * Return Value:
 *	The number of array elements in (*to).
 *	You must new_free() the "to" pointer.
 */
int	new_split_string (char *str, char ***to, int delimiter)
{
	int		segments = 0;
	char *		s;
	int		code_point;
	int		i;
	ptrdiff_t	offset;

	/* First, count the number of segments in 'str' */
	s = (char *)str;
	while ((code_point = next_code_point2(s, &offset, 1)))
	{
		s += offset;
		if (code_point == delimiter)
			segments++;
	}
	segments++;

	/* Create an array for (*to) */
	*to = (char **)new_malloc(sizeof(char *) * segments);
	for (i = 0; i < segments; i++)
		(*to)[i] = NULL;		/* Just in case */

	/* Split up 'str' nulling out each instance of 'delimiter' */
	i = 0;
	s = (char *)str;
	while ((code_point = next_code_point2(s, &offset, 1)))
	{
		s += offset;

		/* If we've found a delimiter.... */
		if (code_point == delimiter)
		{
			/* 
			 * Back up one code point so that 'p' points
			 * at the delimiter again.
			 */
			char *		p = s;

			previous_code_point2(str, p, &offset);
			p += offset;

			/* 
			 * Terminate the string there and put the result
			 * into the result array
			 */
			*p = 0;
			(*to)[i++] = str;
			if (i >= segments)
			{
				privileged_yell("Warning: new_split_string() thought that string had %d parts, but there appear to be more.", segments);
				new_free((void **)&(*to));
				return 0;
			}

			/*
			 * Move the "start of string" to the code point
			 * after the delimiter, so we may continue.
			 */
			str = s;
		}
	}

	/* The final segment is the one terminated by a nul... */
	if (str && *str)
		(*to)[i++] = str;

	/* Return the number of segments in 'str' */
	return segments;
}


int 	check_val (const char *sub)
{
	double sval;
	char *endptr;

	if (!*sub)
		return 0;

	/* get the numeric value (if any). */
	errno = 0;
	sval = strtod(sub, &endptr);

	/* Numbers that cause exceptional conditions in strtod() are true */
        if (errno == ERANGE || isfinite(sval) == 0)
		return 1;

	/* 
	 * - Any string with no leading number
	 * - Any string containing anything after a leading number
	 * - Any string wholly containing a non-zero number
	 * are all true.
	 */
	if (sub == endptr || *endptr || sval != 0.0)
		return 1;

	/* Basically that leaves empty strings and the number 0 as false. */
	return 0;
}

/*
 * Appends 'num' copies of 'app' to the end of 'str'.
 */
char 	*strextend (char *str, char app, int num)
{
	char *ptr = str + strlen(str);

	for (;num;num--)
		*ptr++ = app;

	*ptr = (char) 0;
	return str;
}


/* makes foo[one][two] look like tmp.one.two -- got it? */
char *	remove_brackets (const char *name, const char *args)
{
	char 	*ptr, 
		*right, 
		*result1, 
		*rptr, 
		*retval = NULL;
	ssize_t	span;

	/* XXXX - ugh. */
	rptr = malloc_strdup(name);

	while ((ptr = strchr(rptr, '[')))
	{
		*ptr++ = 0;
		right = ptr;
		if ((span = MatchingBracket(right, '[', ']')) >= 0)
		{
			ptr = right + span;
			*ptr++ = 0;
		}
		else
			ptr = NULL;

		if (args)
			result1 = expand_alias(right, args);
		else
			result1 = right;

		retval = malloc_strdup3(rptr, ".", result1);
		if (ptr)
			malloc_strcat(&retval, ptr);

		if (args)
			new_free(&result1);
		new_free(&rptr);
		rptr = retval;
	}
	return upper(rptr);
}

/* This should use (intmax_t) */
long	my_atol (const char *str)
{
	if (str)
		return (long) strtol(str, NULL, 0);
	else
		return 0L;
}

/* Returns the number of characters they are equal at. */
size_t 	streq (const char *str1, const char *str2)
{
	size_t cnt = 0;

	while (*str1 && *str2 && *str1 == *str2)
		cnt++, str1++, str2++;

	return cnt;
}

double	time_to_next_interval (int interval)
{
	Timespec	right_now, then;

	get_time(&right_now);

	then.tv_nsec = 1000000000 - right_now.tv_nsec;
	if (interval <= 1)
		then.tv_sec = 0;
	else
		then.tv_sec = interval - (right_now.tv_sec + 1) % interval;
	return (double)then.tv_sec + (double)then.tv_nsec / 1000000000;
}


/*
 * An strcpy that is guaranteed to be safe for overlaps.
 * Warning: This may _only_ be called when one and two overlap!
 */
char *	ov_strcpy (char *str1, const char *str2)
{
	if (str2 > str1)
	{
		while (str2 && *str2)
			*str1++ = *str2++;
		*str1 = 0;
	}
	return str1;
}

/*
 * Remove the first 'n' characters from 'str1' by shifting the characters.  
 * This is useful when you are working on a char[] and you would be doing
 * a strcpy anyways.
 */
void	ov_strcpy2 (char *str1, size_t n)
{
	size_t	str1_len, str2_len;

	/* 
	 * Please remember neither of these include the trailing nul.
	 * But whwn we copy them below, we must include it!
	 */
	str1_len = strlen(str1);

	/*
	 * If the number of bytes to be truncated is greater than the
	 * number of bytes we have, then we can just nul the string
	 * and call it a day!
	 */
	if (n >= str1_len)
	{
		*str1 = 0;
		return;
	}

	/*
	 * Otherwise need to copy the string *and the subsequent nul*
	 * -- str2_len + 1 will then include the trailing nul.
	 */
	str2_len = str1_len - n;
	memmove(str1, str1 + n, str2_len + 1);
	return;
}

int 	last_char (const char *string)
{
	if (!string)
		return 0;

	while (string[0] && string[1])
		string++;

	return (int)*string;
}

int	charcount (const char *string, char what)
{
	int x = 0;
	const char *place = string;

	while (*place)
		if (*place++ == what)
			x++;

	return x;
}

char *	chomp (char *s)
{
	char *e = s + strlen(s);

	if (e == s)
		return s;

	while (*--e == '\n')
	{
		*e = 0;
		if (e == s)
			break;
	}

	return s;
}

/*
 * count_char - count the number of instances of a byte in a string.
 *
 * Arguments: 
 *	src 	- A (non-utf8 - sigh) string
 *	look	- A byte to look for in 'src'
 *		  MUST NOT BE NUL (0)
 *
 * XXX This should be utf8-aware
 */
int 	count_char (const char *src, const char look)
{
	const char *t;
	int	cnt = 0;

	/* 'look' must not be 0 -- there is only 1 nul in a string */
	if (look == 0)
		return 1;

	/* XXX This should be utf8 aware */
	while ((t = strchr(src, look)))
		cnt++, src = t + 1;

	return cnt;
}

/*
 * strlpcat - Combine a sprintf() and strlcat().
 *
 * Arguments:
 *	source	- A C string to be appended to
 *	size	- The size of 'source'
 *	format	- A printf() format
 *	...	- Arguments matching the 'format'
 *
 * Return value:
 *	'source' is always returned, even on error
 *
 * Notes:
 *	Since 'source' can never be larger than 'size', we don't let
 *	the 'format' result larger than 'size' either.  This way,
 *	you can use an arbitrarily large 'size'.
 */
char *	strlpcat (char *source, size_t size, const char *format, ...)
{
	va_list args;
	char *	buffer = NULL;

	va_start(args, format);
	malloc_vsprintf(&buffer, format, args);
	va_end(args);

	if (buffer)
		strlcat(source, buffer, size);
	new_free(&buffer);
	return source;
}

/*
 * random_number - Return a random number represented as an unsigned long.
 *
 * Arguments:
 *	l	- (INPUT) Must be 0.  Don't ask why.
 *
 * Return value:
 *	64 bits of randomness packed into an (unsigned long).
 *	You could memmove() those bits out if you wanted to.
 *
 * Notes:
 *	Uses OpenSSL's RNG.  Should use libsodium's.
 */
uint64_t	random_number (unsigned long l)
{
	unsigned char	bytes[8];
	int		err;
	uint64_t	retval;

	if (l != 0)
		return 0;

	err = RAND_bytes(bytes, sizeof(uint64_t));
	if (err != 1)
		return 0;

	memmove(&retval, bytes, sizeof(uint64_t));
	if (retval == 0)
		return random_number(l);
	return retval;

}

/*
 * XXX HAHA~! how clever. Bah.
 */

/*
 * empty - Is this string empty (type 1)?
 *
 * Arguments
 *	str	- A string to inquire as to its empty-ness
 *
 * Return value
 *	1	- The string is NULL or is a zero-length string
 *	0 	- The string is not NULL and is not a zero-length string
 */
int 	empty (const char *str)
{
	if (str && *str)
		return 0;

	return 1;
}


/*
 * is_string_empty - Is this string empty (type 2)?
 *
 * Arguments
 *	str	- A string to inquire as to its empty-ness
 *
 * Return value
 *	1	- The string is NULL or is a zero-length string, 
 *		  or it contains only spaces (defined by isspace(3))
 *	0	- The string is not NULL and contains something that
 *		  is not a space (defined by (isspace(3))
 */
int     is_string_empty (const char *str) 
{
        while (str && *str && isspace(*str))
                str++;
 
        if (str && *str)
                return 0;
 
        return 1;
}

/*
 * universal_next_arg_count:  Remove the first "count" words from "str", 
 *	where ``word'' is defined by all this scary text below here...
 *
 * Arguments:
 *  'str' - A standard word list (words are separated by spaces only)
 *		This string will be modified!
 *  'new_ptr' - A pointer to a variable pointer into which shall be placed
 *		the new start of 'str' after the words have been removed.
 *		It's customary to pass a pointer to "str" for this param.
 *  'count' - The number of words to remove.  If you want to remove one
 *		word, use the next_arg() macro.
 *  'extended' - One of the three "DWORD" macros:
 *		DWORD_NO     - Do not honor double-quoted words in 'str'
 *		DWORD_EXTRACTW - Honor them if /xdebug extractw is on
 *		DWORD_DWORDS - Honor them if /xdebug dword is on
 *		DWORD_YES    - Always honor double-quoted words in 'str'.
 *  'dequote' - The double quotes that surround double-quoted words
 *		should be stripped from the return value.
 *
 * Definition:
 *  A "word" is either a "standard word" or a "double quoted word".
 *  A "standard word" is one or more characters that are not spaces, as 
 *      defined by your locale's "isspace(3)" rules.  A "standard word" 
 *      is separated from other "standard words" by spaces, as defined 
 *      by "isspace(3)".  "Standard words" do not contain any spaces.
 *  A "double quoted word" is zero or more characters that are surrounded
 *	by double quotes (").  A word is considered "double quoted" if it
 *	begins with a double quote that occurs at the start of the string,
 *	or immediately after one or more spaces as defined by isspace(3);
 *	and if it ends with a double quote that occurs at the end of the
 *	string or immediately before one or more spaces.  Every word that
 *	is not a "double quoted word" as defined here is a Standard Word.
 *
 *  If "dequote" is 0, then any Double Quoted Words shall be modified to
 *	remove the double quotes that surround them.  Dequoting multiple
 *	words is expensive.
 *
 * Return value:
 *  The first position of the first word in 'str'; the start of a string
 *	that includes the first 'count' words in 'str', perhaps modified
 *	by the above rules.  Spaces between words are retained, but words
 *	before the first word and after the last word will be trimmed.
 *  Furthermore, because the space character after the last word in
 *	the return value shall be filled in with a NUL character, the 
 *	'*new_ptr' value will be set to the position after this NUL.
 *  Subject to the following conditions:
 *	If "str" is NULL or a zero-length string, NULL is returned.
 *	If "str" contains only spaces the return value shall be a
 *		zero-length string.
 *	If "str" does not contain more words than requested, The return
 *		value shall be as normal, but '*new_ptr' shall be set to
 *		the nul at the end of 'str'
 *
 * Notes:
 *  "Contain more words than requested" means if you request 1 word
 *	and there is only one word in 'str', then the return value 
 *	will point to that word, but '*new_ptr' will be set to the nul
 *	following that word
 *  You can loop over a string, pulling each word off doing something
 *	like the following:
 *		while ((ptr = universal_next_arg_count(str, &str, 1, 1, NULL))) {
 *			... operate on ptr ...
 *		}
 *  'str' will be modified, so if you need to remove words from a
 *	(const char *), make a LOCAL_COPY() of it first.
 *
 * There are some shorthand macros available:
 * 1. Only honor standard words, never honor double quoted words (dwords) under any circumstance
 * 	GET_UWORD_ARG(dest, src)
 *	next_arg(char *str, char **new_ptr);
 *		pull off the first standard word.  Dwords are never honored, no matter what.
 *	next_arg_count(char *str, char **new_ptr, int count);
 *		pull off the first <count> standard words.  Dwords are never honored, no matter what.
 *
 * 2. Double quoted words are honored under every circumstance
 * 	GET_DWORD_ARG(dest, src)
 *	new_next_arg(char *str, char **new_ptr);
 *		pull off the first dword or word.  Dwords are always honored, no matter what.
 *	new_next_arg_count(char *str, char **new_ptr, int count);
 *		pull off the first <count> dwords or words.  Dwords are always honored no matter what.
 *
 * 3. Double quoted words are honored only if /xdebug extratw is on
 * 	next_earg(char *str, char **new_ptr);
 *		pull off the first dword[*] or word.  [*]Dwords are honored only if /xdebug extractw is on
 *
 * 4. Double quoted words are honored only if /xdebug dword is on
 * 	GET_FUNC_ARG(dest, src)
 *	next_func_arg(char *str, char **new_ptr);
 *		pull off the first dword[*] or word.  [*]Dwords are honored only if /xdebug dword is on
 *
 */
char *	universal_next_arg_count (char *str, char **new_ptr, int count, int extended, int dequote, const char *delims)
{
	if (!str || !*str)
		return NULL;

	while (str && *str && my_isspace(*str))
		str++;

	debug(DEBUG_EXTRACTW_DEBUG, ">>>> universal_next_arg_count: Start: [%s], count [%d], extended [%d], dequote [%d], delims [%s]", str, count, extended, dequote, delims);

	real_move_to_abs_word(str, (const char **)new_ptr, count, extended, delims);
	debuglog(">>>> universal_next_arg_count: real_move_to_abs_word: str [%s] *new_ptr [%s]", str, *new_ptr);

	if (**new_ptr && *new_ptr > str)
	{
		(*new_ptr)[-1] = 0;
		debug(DEBUG_EXTRACTW_DEBUG, ">>>> universal_next_arg_count: real_move_to_abs_word: str [%s] *new_ptr [%s] strlen [%ld]", 
				str, *new_ptr, (long)strlen(*new_ptr));
	}
	else
	{
		debug(DEBUG_EXTRACTW_DEBUG, ">>>> universal_next_arg_count: real_move_to_abs_word: not snipping");
	}

	/* XXX Is this really correct? This seems wrong. */
	remove_trailing_spaces(str, 1);
	debug(DEBUG_EXTRACTW_DEBUG, ">>>> universal_next_arg_count: removed trailing spaces [%s]", str);

	/* Arf! */
	if (dequote == -1)
	{
		if (extended == DWORD_EXTRACTW)
			if (x_debug & DEBUG_EXTRACTW)
				dequote = 1;
			else
				dequote = 0;
		else if (extended == DWORD_DWORDS)
			if (x_debug & DEBUG_DWORD)
				dequote = 1;
			else
				dequote = 0;
		else if (extended == DWORD_YES)
			dequote = 1;
		else
			dequote = 0;
	}

	if (dequote)
	{
		debug(DEBUG_EXTRACTW_DEBUG, ">>>> universal_next_arg_count: dequoting - count [%d], extended [%d] delims [%s]", count, extended, delims);
		dequoter(&str, count == 1 ? 0 : 1, extended, delims);
	}

	debug(DEBUG_EXTRACTW_DEBUG, "<<<< universal_next_arg_count: End:   [%s] [%s]", str, *new_ptr);

	return str;
}

/*
 * dequoter: Remove double quotes around Double Quoted Words
 *
 * Arguments:
 *  'str' - A pointer to a string that contains Double Quoted Words.
 *		Double quotes around Double Quoted Words in (*str) will be
 *		removed.
 *  'full' - Assume '*str' contains more than one word and an exhaustive
 *		dequoting is neccessary.  THIS IS VERY EXPENSIVE.  If '*str'
 *		contains one word, this should be 0.
 *  'extended' - The extended word policy for this string.  This should 
 *		usually be DWORD_YES unless you're doing something fancy.
 *
 * Return value:
 *	There is no return value, but '*str' may be modified as
 *	described in the above notes.
 *
 * Notes:
 *	None.
 *
 * XXXX This needs to be rewritten.  I don't understand this any more.
 */
void	dequoter (char **str, int full, int extended, const char *delims)
{
	int	simple;
	char	what;
	size_t	orig_size;
	size_t	c;

	/* For the invalid/missing/empty values, do nothing */
	if (str == NULL || (*str == NULL) || (c = strlen(*str)) == 0)
		return;

	/* So now we've established that str is a non-zero-length string */
	/* (*str)[c] will thus point at "the char before the nul" */
	orig_size = c;
	c--;

	/*
	 * Solve the problem of a string with one word...
	 */
	if (full == 0)
	{
	    /* 
	     * If the string contains only one character,
	     * then it cannot contain two delims, can it?  
	     * Return the string unchanged.
	     */
	    if (c == 0)
		return;

	    /*
	     * XXXX It is entirely possible this is wrong.
	     * It's not clear to me if delims is ever supposed to be NULL
	     * or if it is, how it should behave.
	     */
	    if (!delims)
		delims = "\"";

	    /* If delims contains only one character, it is "simple" */
	    if (*delims && !delims[1])
	    {
		simple = 1;
		what = delims[0];
		debug(DEBUG_EXTRACTW_DEBUG, "#### dequoter: Dequoting [%s] simply with delim [%c]", *str, what);
	    }
	    else
	    {
		simple = 0;
		what = -1;
		debug(DEBUG_EXTRACTW_DEBUG, "#### dequoter: Dequoting [%s] fully with delims [%s]", *str, delims);
	    }

	    if (((simple == 1 && **str == what) || 
	         (simple == 0 && strchr(delims, **str))))
	    {
		debug(DEBUG_EXTRACTW_DEBUG, "#### dequoter: simple string starts with delim...");

		/* 
		 * ... And if it ends with a delim,
		 * EXCEPT IF IT IS A STRING CONTAINING ONLY A SINGLE DELIM...
		 * XXX I'm choosing to pass through a single delim instead of
		 *	chomping it.  I'm not sure if this is the right choice.
		 * 
		 * You may be looking askance at (*str)[c], but we checked for 
		 * c <= 0 above -- so we know **str is a different char than (*str)[c].
		 */
		if (((simple == 1 && (*str)[c] == what) ||
		     (simple == 0 && strchr(delims, (*str)[c]))))
		{
			debug(DEBUG_EXTRACTW_DEBUG, "#### dequoter: simple string ends with delim...");
			debug(DEBUG_EXTRACTW_DEBUG, "dequoter: before: *str [%s], c [%ld]", *str, c);

			/* Kill the closing quote. */
			(*str)[c] = 0;
			c--;

			debug(DEBUG_EXTRACTW_DEBUG, "dequoter: middle: *str [%s], c [%ld]", *str, c);

			/* Kill the opening quote. */
			(*str)++;
			/* If we were using 'c' after this, we'd need to do c--; again! */

			debug(DEBUG_EXTRACTW_DEBUG, "dequoter: after: *str [%s]", *str);
		}
	    }
	    return;
	}

	/*
	 * I'm going to perdition for writing this, aren't I...
	 */
	else
	{
		char *	orig_str;	/* Where to start the dest string */
		char *	retval;		/* our temp working buffer */
		size_t	retval_size;	/* How long retval is */
		char *	this_word;	/* The start of each word */

		retval_size = orig_size * 2 + 2;
		retval = alloca(retval_size);
		*retval = 0;		/* Prep retval for use... */

		/*
		 * Solve the problem of dequoting N words iteratively by 
		 * solving the problem for the first word and repeating
		 * until we've worked through the entire list.  Then copy
		 * the results back to the original string.
		 */
		orig_str = *str;	/* Keep this for later use */
		while ((this_word = universal_next_arg_count(*str, str, 1, extended, 0, delims)))
		{
			dequoter(&this_word, 0, extended, delims);
			strlcat(retval, space, retval_size);
			strlcat(retval, this_word, retval_size);
		}

		/* Now 'retval' begins with a space (see above) if it contains anything */
		if (*retval == ' ')
			retval++;

		*orig_str = 0;
		strlcpy(orig_str, retval, orig_size + 1);
		*str = orig_str;
	}
}


char *	new_new_next_arg_count (char *str, char **new_ptr, char *type)
{
	char *	kludge;

	/* Skip leading spaces, blah blah blah */
        while (str && *str && my_isspace(*str))
                str++;

	if (!str || !*str)
		return NULL;

	if (*str == '\'')
		*type = '\'';
	else
		*type = '"';

	kludge = alloca(2);
	kludge[0] = *type;
	kludge[1] = 0;
	return universal_next_arg_count(str, new_ptr, 1, DWORD_YES, 1, kludge);
}

/*
 * yanks off the last word from 'src'
 * kinda the opposite of next_arg
 */
char *	last_arg (char **src, int extended)
{
	char 	*mark, 
		*start;

	start = *src;
	mark = start + strlen(start);

	/* Always support double-quoted words. */
	move_word_rel(start, (const char **)&mark, -1, extended, "\"");

	if (mark > start)
		mark[-1] = 0;
	else
		*src = NULL;		/* We're done, natch! */

	dequoter(&mark, 0, extended, "\"");
	return mark;
}

char *	endstr (char *src)
{
	if (!src)
		return NULL;
	while (*src)
		src++;
	return src;
}


/* USER MODES */
void	add_mode_to_str (char *modes, size_t len, int mode)
{
	char c, *p, *o;
	char *	new_modes;
	int	i;

	if (!modes)
		return;

	/* 
	 * 'c' is the mode that is being added
	 * 'o' is the umodes that are already set
	 * 'p' is the string that we are building that adds 'c' to 'o'.
	 */
	c = (char)mode;
	o = modes;
	new_modes = alloca(1024);	/* Too huge for words */
	p = new_modes;

	/* Copy the modes in 'o' that are alphabetically less than 'c' */
	for (i = 0; o[i]; i++)
	{
		if (o[i] >= c)
			break;
		*p++ = o[i];
	}

	/* If 'c' is already set, copy it, otherwise add it. */
	if (o[i] == c)
		*p++ = o[i++];
	else
		*p++ = c;

	/* Copy all the rest of the modes */
	for (; o[i]; i++)
		*p++ = o[i];

	/* Nul terminate the new string and reset the server's info */
	*p++ = 0;
	strlcpy(modes, new_modes, len);
}

void	remove_mode_from_str (char *modes, size_t len, int mode)
{
	char c, *o, *p;
	char *	new_modes;
	int	i;

	if (!modes)
		return;

	/* 
	 * 'c' is the mode that is being deleted
	 * 'o' is the umodes that are already set
	 * 'p' is the string that we are building that adds 'c' to 'o'.
	 */
	c = (char)mode;
	o = modes;
	new_modes = alloca(1024);	/* Too huge for words */
	p = new_modes;

	/*
	 * Copy the whole of 'o' to 'p', except for any instances of 'c'.
	 */
	for (i = 0; o[i]; i++)
	{
		if (o[i] != c)
			*p++ = o[i];
	}

	/* Nul terminate the new string and reset the server's info */
	*p++ = 0;
	strlcpy(modes, new_modes, len);
}

void 	clear_modes (char *modes)
{
	*modes = 0;
}

#if 0
void	update_mode_str (char *modes, size_t len, const char *changes)
{
	int		onoff = 1;

	if (!modes)
		return;

	for (; *changes; changes++)
	{
		if (*changes == '-')
			onoff = 0;
		else if (*changes == '+')
			onoff = 1;
		else if (onoff == 1)
			add_mode_to_str(modes, len, (int)*changes);
		else if (onoff == 0)
			remove_mode_from_str(modes, len, (int)*modes);
	}
	update_all_status();
}
#endif

/*
 * This function is 8 bit clean (it ignores nuls) so please do not just
 * whimsically throw it away!
 */
ssize_t	searchbuf (const char *str, size_t start, size_t end, int find)
{
	size_t	counter;

	for (counter = 0;;)
	{
		if (start + counter >= end)
			return -1;
		if ((unsigned char)str[start + counter] == (unsigned char)(char)find)
			return counter;
		counter++;
	}

	return -1;		/* Eh, whatever */
}

/*
 * after_expando: This replaces some much more complicated logic strewn
 * here and there that attempted to figure out just how long an expando 
 * name was supposed to be.  Well, now this changes that.  This will slurp
 * up everything in 'start' that could possibly be put after a $ that could
 * result in a syntactically valid expando.  All you need to do is tell it
 * if the expando is an rvalue or an lvalue (it *does* make a difference)
 */
static 	const char *lval[] = { "rvalue", "lvalue" };
char *	after_expando (char *start, int lvalue, int *call)
{
	char	*rest;
	char	*str;

	if (!*start)
		return start;

	/*
	 * One or two leading colons are allowed
	 */
	str = start;
	if (*str == ':')
		if (*++str == ':')
			++str;

	/*
	 * This handles 99.99% of the cases
	 */
	while (*str && (isalpha(*str) || isdigit(*str) || 
				*str == '_' || *str == '.'))
		str++;

	/*
	 * This handles any places where a var[var] could sneak in on
	 * us.  Supposedly this should never happen, but who can tell?
	 */
	while (*str == '[')
	{
		ssize_t span;

		if ((span = MatchingBracket(str + 1, '[', ']')) < 0)
		{
			if (!(rest = strchr(str, ']')))
			{
				yell("Unmatched bracket in %s (%s)", 
						lval[lvalue], start);
				return endstr(str);
			}
		}
		else
			rest = str + 1 + span;

		str = rest + 1;
	}

	/*
	 * Rvalues may include a function call, slurp up the argument list.
	 */
	if (!lvalue && *str == '(')
	{
		ssize_t span;

		if ((span = MatchingBracket(str + 1, '(', ')')) < 0)
		{
			if (!(rest = strchr(str, ')')))
			{
				yell("Unmatched paren in %s (%s)", 
						lval[lvalue], start);
				return endstr(str);
			}
		}
		else
			rest = str + 1 + span;

		*call = 1;
		str = rest + 1;
	}

	/*
	 * If the entire thing looks to be invalid, perhaps its a 
	 * special built-in expando.  Check to see if it is, and if it
	 * is, then slurp up the first character as valid.
	 * Also note that $: by itself must be valid, which requires
	 * some shenanigans to handle correctly.  Ick.
	 */
	if (str == start || (str == start + 1 && *start == ':'))
	{
	    int	is_builtin = 0;

	    if (!lvalue)
	    {
		/* XXX Hardcoding these is a hack. XXX */
		if (*start == '.' || *start == ',' || *start == ':' ||
		    *start == ';' || *start == '$')
			is_builtin = 1;

		if (is_builtin && (str == start))
			str++;
	    }
	}


	/*
	 * All done!
	 */
	return str;
}


/****************************************************************************/
/*
 * Here's the plan.  A "Bucket" is a container of key-value pairs, except
 * the "value" is expected to be a C object.
 *
 * You start by creating a Bucket object, and pass that into a bucket collector.  
 * What you should get back is an array of structs that contain a name 
 * and a pointer.  You never own anything in the bucket, it belongs to the
 * collector.  If the collector malloc()s memory, it must provide a free
 * function when you're done with the bucket.
 *
 * struct BucketItem {
 *	const char *name;
 *	void *stuff;
 * };
 *
 * struct Bucket {
 *	int numitems;
 *	int max;
 *	BucketItem *list;
 * };
 */
/*
 * To conceptualize this as JSON
 *
 *  [ 
 *	{ "name": <name>, "stuff": <(void *) ptr>},
 *	{ "name": <name>, "stuff": <(void *) ptr>}
 *  ]
 *
 * If JSON supported void pointers, i suppose i would use that.
 * That gives me an idea...
 */
Bucket *new_bucket (void)
{
	Bucket *b;
	int	i;

	b = (Bucket *)new_malloc(sizeof(Bucket));
	b->numitems = 0;
	b->max = 16;
	b->list = NULL;
	RESIZE(b->list, BucketItem, b->max);
	for (i = 0; i < b->max; i++)
	{
		b->list[i].name = NULL;
		b->list[i].stuff = NULL;
	}
	return b;
}

void	free_bucket (Bucket **b)
{
	if ((*b)->list)
		new_free((char **)&((*b)->list));
	new_free(b);
}

void	add_to_bucket (Bucket *b, const char *name, void *stuff)
{
	int i, newsize;

	if (!b)
	{
		privileged_yell("add_to_bucket: A null bucket was passed in");
		return;
	}

	/*
	 * Determine whether b->list[b->numitems] is an overrun,
	 * and if it is, extend b->list so it's big enough.
	 *
	 * So at this point, b->numitems points at the "next" place
	 * ie, b->max = 10, so b->list[0..9]
	 * So we have to resize if b->numitems == b->max
	 */
	if (b->numitems == b->max)
	{
		/*
		 * so if b->max is 10, then newsize is 20.
		 *, ie, 0..9 -> 0..19
		 */
		newsize = b->max * 2;
		RESIZE(b->list, BucketItem, newsize);
		if (!b->list)
			panic(1, "add_to_bucket: RESIZE(b->list) failed.");

		/* 
		 * Then we go from b->max (10) to newsize - 1 (19)
		 * and then initialize each one.
		 */
		for (i = b->max; i < newsize; i++)
		{
			b->list[i].name = NULL;
			b->list[i].stuff = NULL;
		}

		/*
		 * Then we reset 'max' (oldval: 10) to newsize (20)
		 * and we allow use of b->list[0..19]
		 */
		b->max = newsize;
	}

	b->list[b->numitems].name = name;
	b->list[b->numitems].stuff = stuff;
	b->numitems++;
}

/*
 * vmy_strnicmp() compares given string against a set of strings, 
 * and returns the indexnumber of the first string which matches
 */
int	vmy_strnicmp (size_t len, char *str, ...)
{
	va_list ap;
	int ret = 1;
	char *cmp;

	va_start(ap, str);
	while ((cmp = va_arg(ap, char *)) != NULL)
	{
		if (my_strnicmp(cmp,str,len))
			ret++;
		else
			break;
	}
	va_end(ap);
	return (cmp == NULL) ? 0 : ret;
}

/*
 * XXX I don't like that this iterates over the string byte by byte,
 * especially when 'oldstr' or 'newstr' might be multi-bytes.
 * This runs a non-zero risk (i guess?) of the subsequent bytes of a 
 * utf8 sequence matching up previous bytes of a utf8 sequence.
 * But I don't believe that's valid -- I should just rewrite it to be safer.
 */
char *	substitute_string (const char *string, const char *oldstr, const char *newstr, int case_sensitive, int global)
{
	char *	retval;
	int	i;
	size_t	retvalsize;
	size_t	oldlen, oldcplen, minmatch;
	size_t	newlen;
	size_t	stringlen;
	const char *	p;
	int	max_matches;

	/* 
	 * For string sensitive cases, we use regular old strncmp,
	 * which doesn't know about utf8 and doesn't care.
	 * For string INSENSITIVE cases, we use our strnicmp,
	 * which DOES know about utf8, and works on code points, not bytes.
	 */
	if (!(oldlen = strlen(oldstr)))
		return malloc_strdup(string);
	oldcplen = quick_code_point_count(oldstr);

	/* XXX ok. so it's a hack. */
	if (global)
		max_matches = 99999;
	else
		max_matches = 1;

	newlen = strlen(newstr);
	stringlen = strlen(string);

	/*
	 * Each match consumes at least 'oldlen' bytes when case sensitive.
	 * When case insensitive, the matched text can be shorter than
	 * 'oldstr' (eg, 'ı' (2 bytes) matches 'i' (1 byte)). bit eacj
	 * matched code point still consumes at least one byte.
	 */
	minmatch = (case_sensitive == 1) ? oldlen : ((oldcplen) ? oldcplen : 1);
	retvalsize = (((stringlen / minmatch) + 1) * newlen) + (stringlen * 2);

	/* 
	 * Oh, what the hey...
	 */
	retval = new_malloc(retvalsize);
	i = 0;

	/*
	 * XXX At first glance this seems horrible, but really, it's not!
	 * So strn[i]cmp() is O(N), that's true, but it returns immediately
	 * upon the first failure -- which means that for each non-matching
	 * position, strnicmp is O(1); so doing this for each byte is not
	 * fully O(N^2).
	 */
	for (p = string; *p; p++)
	{
	    /* If we are still willing to make substitutions... */
	    if (max_matches > 0)
	    {
		int	found = 0;
		size_t	matchlen = oldlen;

		/* For case sensitive searches, we use strncmp */
		if (case_sensitive == 1)
		{
			if (!strncmp(p, oldstr, oldlen))
				found = 1;
		}
		/* For case insensitive searches, we use my_strnicmp */
		else
		{
			if (!my_strnicmp(p, oldstr, oldcplen))
			{
				const char *	q;
				size_t		n;
				ptrdiff_t	off;

				found = 1;

				/*
				 * The matched text might not be the
				 * same number of bytes as 'oldlen',
				 * so measure how many bytes the 
				 * oldcplen code points take up here.
				 */
				for (q = p, n = 0; n < oldcplen; n++)
				{
					if (next_code_point2(q, &off, 1) == 0)
						break;
					q += off;
				}
				if ((matchlen = q - p) < 1)
					matchlen = 1;
			}
		}

		/* If we found it... */
		if (found)
		{
			/* We copy in the replacement string */
			const char *s;

			for (s = newstr; *s; s++)
				retval[i++] = *s;
			if (global == 0)
				global = -1;
			p += matchlen - 1;

			/* We decrease the number of permitted substitutions */
			max_matches--;

			/* And then skip to the next character in src */
			continue;
		}
	    }

	    /* 
	     * If this char doesn't begin the string to be removed,
	     * then we just copy this char and continue on.
	     */
	    retval[i++] = *p;
	}

	retval[i] = 0;

	/* Bail if we accidentally caused a buffer overflow. */
	if (i > (int)retvalsize)
	    panic(1, "substitute [%s] with [%s] in [%s] overflows [%ld] chars", 
			oldstr, newstr, string, (long)retvalsize);

	return retval;
}

/*
 * This function implements the guts of $fix_width(), and is also used by 
 * /set indent.  It returns a copy of 'orig_str' that is guaranteed to be
 * exactly 'newlen' columns when displayed on the screen, either by truncating
 * it or filling it out with 'fillchar'.
 * Justify is -1 for left, 0 for center, or 1 for right; only -1 is supported
 * for now.
 */


/* 
 * fix_string_width - Format "orig_str" so it takes up 'newlen' columns
 *
 * Arguments:
 *	orig_str - The string to be formatted
 *	justify	 - -1 : Left Justify; 0 : Center; 1 : Right Justify
 *	fillchar - A Code Point to use to fill (usually a space)
 *	newlen	 - How many columns the result should be.
 *	chop	 - Whether too-long strings should be chopped off (or not)
 *
 * For this function, "length" means "display columns", as opposed to 
 * a count of "bytes" or "code points" like other columns use.
 *
 * If "orig_str" is longer than "newlen", then it is truncated per "justify"
 *	-1	Left Justify: The right part is chopped off
 *	 0	Center: Approximately the same amount is taken off both sides
 *	 1 	Right Justify: The left part is chopped off.
 *
 * If "orig_str" is shorter than "newlen" then extra chars are added 
 * per "justify"
 *	-1	Left Justify: "fillchar" is added to the end of the string
 *	0	Center: Approximately the same is added to both sides
 *	1	Right Justify: "fillchar" is added to the start of string
 *
 * In any case, the result should be 'newlen' columns.
 * Now technically, 'fillchar' could be a multi-byte character, which may
 * result in a string that can't be exactly 'newlen' columns.  That would
 * be terrible, wouldn't it?  Don't do that.
 *
 */
char *	fix_string_width (const char *orig_str, int justify, int fillchar, size_t newlen, int chop)
{
	/*
	 * Here's the plan....
	 * 
	 * let 'input' be normalized 'new_str'
	 * let 'input_col' = column_count(input).
	 * let 'fill_col' = quick_column_count(fillchar).
	 * we want a string taking up 'newlen' columns,
	 * where 'input_str' is 'justify'd in it.
	 *
	 * We want to calculate:
	 * 1) How many columns to chop off the left of input_str
	 * 2) How many columns to chop off the right of input_str
	 * 3) How many instances of 'pad' on the left
	 * 4) How many instances of 'pad' on the right
	 *
	 *	col_adjustments = newlen - str_col
	 *	if (col_adjustments < 0)	// orig_str too big 
	 *		if (justify = left)
	 *			right_chop = (-col_adjustments)
	 *		else if (justify = center)
	 * 			left_chop = (-col_adjustments) / 2;
	 *			right_chop = (-col_adjustments) - left_chop;
	 *		else (justify = right)
	 *			left_chop = (-col_adjustments)
	 *	else if (col_adjustments == 0)	// orig_str is exactly right
	 *		left_chop = 0
	 *		right_chop = 0
	 *	else 				// orig_str too short
	 *		if (justify = left)
	 *			right_add = (-col_adjustments)
	 *		else if (justify = center)
	 *			left_add = (-col_adjustments) / 2
	 *			right_add = (-col_adjustments) - left_add
	 *		else (justify = right)
	 *			left_add = (-col_adjustments)
	 *
	 *	new_str = orig_str
	 *	for (x = 0, x < left_chop; x++)
	 *		chop_column(&new_str);
	 *	for (x = 0, x < right_chop; x++)
	 *		chop_column_end(&new_str);
	 *	for (x = 0; x < left_add; x++)
	 *		left_padstr += fill_col
	 *	for (x = 0; x < right_add; x++)
	 *		right_padstr += fill_col
	 *	result = left_padstr + new_str + right_padstr
	 */

	char *	orig_str_copy;
	char *	input;
	int	input_cols;
	char *	fillstr;
	int	adjust_columns;
	int	left_chop = 0, right_chop = 0;
	int	left_add = 0, right_add = 0;
	char *	new_str;
	char *	retval = NULL;
	char *	result;
	int	x;

	/* Normalize and count the input string */
	orig_str_copy = LOCAL_COPY(orig_str);
	input = new_normalize_string(orig_str_copy, 0, display_line_mangler);
	input_cols = output_with_count(input, 0, 0);

	/* Normalize and count the fill char */
	if (codepoint_numcolumns(fillchar) != 1)
		fillchar = ' ';		/* No time for this nonsense. */

	fillstr = alloca(16);
	ucs_to_utf8(fillchar, fillstr, 16);

	/* How many columns do we need to adjust? */
	adjust_columns = (int)newlen - (int)input_cols;

	/* Now figure out left/right chop, left/right pad */
	if (adjust_columns < 0) {		/* string is too long */
		if (justify == -1)
			right_chop = -adjust_columns;
		else if (justify == 0) {
			left_chop = (-adjust_columns) / 2;
			right_chop = (-adjust_columns) - left_chop;
		} else	/* justify == 1 */ 
			left_chop = -adjust_columns;
	} else if (adjust_columns == 0) {
		left_chop = 0;
		right_chop = 0;
	} else	/* adjust_columns > 0 */ {	/* string is too short */
		if (justify == -1)
			right_add = adjust_columns;
		else if (justify == 0) {
			left_add = adjust_columns / 2;
			right_add = adjust_columns - left_add;
		} else
			left_add = adjust_columns;
	}

	/* Do the chops */
	new_str = input;
	if (chop)
	{
		int	cols_new;

		chop_columns((char **)&new_str, left_chop);
		chop_final_columns((char **)&new_str, right_chop);

		/*
		 * A double width character can't be cut in half, so if
		 * one straddles a chop point we may be a column too wide
		 * (chop_final_columns keeps it) or too narrow 
		 * (chop_columns drops it).  Fix that up so the result
		 * really is 'newlen' columns.
		 */
		cols_new = (int)output_with_count(new_str, 0, 0);
		if (cols_new > (int)newlen)
		{
			chop_final_columns((char **)&new_str, cols_new - (int)newlen + 1);
			cols_new = (int)output_with_count(new_str, 0, 0);
		}
		if (adjust_columns < 0 && cols_new < (int)newlen)
		{
			if (justify == 1)
				left_add += (int)newlen - cols_new;
			else
				right_add += (int)newlen - cols_new;
		}
	}

	/* Assemble the final string */
	for (x = 0; x < left_add; x++)
		malloc_strcat(&retval, fillstr);
	malloc_strcat(&retval, new_str);
	for (x = 0; x < right_add; x++)
		malloc_strcat(&retval, fillstr);

	result = denormalize_string(retval);

	new_free(&input);
	new_free(&retval);
	return result;
}

/****************************************************************************/
#define ENCODER(x) \
static ssize_t	x ## _encoder (const char *__U(orig), size_t __U(orig_len), const void *__U(meta), size_t __U(meta_len), char *__U(dest), size_t __U(dest_len))
#define DECODER(x) \
static ssize_t	x ## _decoder (const char *__U(orig), size_t __U(orig_len), const void *__U(meta), size_t __U(meta_len), char *__U(dest), size_t __U(dest_len))

ENCODER(len)
{
	snprintf(dest, dest_len, "%ld", (long)orig_len);
	return strlen(dest);
}

/* Based in whole or in part on code contributed by SrFrOg in 1999 */
ENCODER(url)
{
	static const char safe[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
				   "abcdefghijklmnopqrstuvwxyz"
				   "0123456789-._~";
        static const char hexnum[] = "0123456789ABCDEF";
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;

	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
	    if (orig[orig_i] == 0 || !strchr(safe, orig[orig_i]))
            {
		unsigned c = (unsigned)(unsigned char)orig[orig_i];

		if (dest_i < dest_len)	
			dest[dest_i++] = '%';
		if (dest_i < dest_len)	
			dest[dest_i++] = hexnum[c >> 4];
		if (dest_i < dest_len)	
			dest[dest_i++] = hexnum[c & 0x0f];
	    }
	    else
	    {
		if (dest_i < dest_len)
			dest[dest_i++] = orig[orig_i];
	    }
        }

	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

#define XTOI(x)                                         \
(                                                       \
        ((x) >= '0' && (x) <= '9')                      \
                ? ((x) - '0')                           \
                : ( ((x) >= 'A' && (x) <= 'F')          \
                    ? (((x) - 'A') + 10)                \
                    : ( ((x) >= 'a' && (x) <= 'f')      \
                        ?  (((x) - 'a') + 10)           \
                        : -1                            \
                      )                                 \
                  )                                     \
)

/* Based in whole or in part on code contributed by SrFrOg in 1999 */
DECODER(url)
{
	size_t	orig_i, dest_i;
	int	val1, val2;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (!*orig)
	{
		*dest = 0;
		return 0;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
	    if (orig[orig_i] == '%' && orig_len - orig_i >= 3 &&
		(((val1 = XTOI(orig[orig_i+1])) != -1) &&
		 ((val2 = XTOI(orig[orig_i+2])) != -1)))
	    {
		orig_i += 2;
		if (dest_i < dest_len) 
			dest[dest_i++] = (char) ((val1 << 4) | val2);
	    }
	    else
		if (dest_i < dest_len) 
			dest[dest_i++] = orig[orig_i];
	}

	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

ENCODER(enc)
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
		if (dest_i < dest_len)
		   dest[dest_i++] = ((unsigned char)orig[orig_i] >> 4) + 0x41;
		if (dest_i < dest_len)
		   dest[dest_i++] = ((unsigned char)orig[orig_i] & 0x0f) + 0x41;
	}
	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

DECODER(enc)
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (!*orig)
	{
		*dest = 0;
		return 0;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i + 1 < orig_len; orig_i += 2)
	{
	    if (dest_i < dest_len)
		dest[dest_i++] = (char) (((orig[orig_i] - 0x41) << 4) | 
				          (orig[orig_i+1] - 0x41));
	}

	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

/*****************************************************************************/
/* Begin BSD licensed code */
/*
 * Copyright (c) 1995-2001 Kungliga Tekniska Ho"gskolan
 * (Royal Institute of Technology, Stockholm, Sweden).
 * All rights reserved.
 *
 * This is licensed under the 3-clause BSD license, which is found in compat.c
 */
static char base64_chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int      posfunc (const char *base, char c)
{
    const char *p;
    for (p = base; *p; p++)
        if (*p == c)
            return p - base;
    return -1;
}

static ssize_t	b64_general_encoder (const char *__U(orig), size_t __U(orig_len), const void *__U(meta), size_t __U(meta_len), char *__U(dest), size_t __U(dest_len), const char *__U(base))
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; )
	{
	    unsigned	c = (unsigned)(unsigned char)orig[orig_i];
	    c *= 256;
	    if (orig_i+1 < orig_len)
		c += (unsigned)(unsigned char)orig[orig_i+1];
	    c *= 256;
	    if (orig_i+2 < orig_len)
		c += (unsigned)(unsigned char)orig[orig_i+2];

	    if (dest_i < dest_len)
		dest[dest_i]   = base[(c & 0x00fc0000) >> 18];
	    if (dest_i+1 < dest_len)
		dest[dest_i+1] = base[(c & 0x0003f000) >> 12];
	    if (dest_i+2 < dest_len)
		dest[dest_i+2] = base[(c & 0x00000fc0) >> 6];
	    if (dest_i+3 < dest_len)
		dest[dest_i+3] = base[(c & 0x0000003f) >> 0];

	    if (orig_i+2 >= orig_len && dest_i + 3 < dest_len)
		dest[dest_i+3] = '=';
	    if (orig_i+1 >= orig_len && dest_i + 2 < dest_len)
		dest[dest_i+2] = '=';

	    dest_i += 4;
	    orig_i += 3;
	}
	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

ENCODER(b64)
{
	return b64_general_encoder(orig, orig_len, meta, meta_len, dest, dest_len, base64_chars);
}


#define DECODE_ERROR 0xFFFFFFFF
static unsigned int     token_decode (const char *base, const char *token)
{
    int i;
    unsigned int val = 0;
    int marker = 0;

    if (strlen(token) < 4)
        return DECODE_ERROR;
    for (i = 0; i < 4; i++) {
        val *= 64;
        if (token[i] == '=')
            marker++;
        else if (marker > 0)
            return DECODE_ERROR;
        else
	{
	    int d = posfunc(base, token[i]);
	    if (d < 0 || d > 63)
		return DECODE_ERROR;
            val += d;
	}
    }
    if (marker > 2)
        return DECODE_ERROR;
    return (marker << 24) | val;
}

static ssize_t	b64_general_decoder (const char *__U(orig), size_t __U(orig_len), const void *__U(meta), size_t __U(meta_len), char *__U(dest), size_t __U(dest_len), const char *__U(base))
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (!*orig)
	{
		*dest = 0;
		return 0;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i += 4)
	{
	    unsigned val = token_decode(base, orig + orig_i);
	    unsigned marker = (val >> 24) & 0xff;

	    if (val == DECODE_ERROR)
		break;

	    if (dest_i < dest_len)
	        dest[dest_i++] = (char) ((val >> 16) & 0xff);
	    if (marker < 2)
		if (dest_i < dest_len)
		    dest[dest_i++] = (char) ((val >> 8) & 0xff);
	    if (marker < 1)
		if (dest_i < dest_len)
		    dest[dest_i++] = (char) (val & 0xff);
	}
	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

DECODER(b64)
{
	return b64_general_decoder(orig, orig_len, meta, meta_len, dest, dest_len, base64_chars);
}

/* End BSD licensed stuff (see compat.c!) */


/*
 * base85_encode -- Convert a binary blob to a base85 ascii string
 * Well, technically it's "ascii85", with the <~...~> wrapper.
 *
 * Arguments:
 *	input 		- (INPUT) A blob of binary data
 *	input_len	- (INPUT) How many bytes are in 'input'
 *	output		- (OUTPUT) Where to place the output
 *			  Encoded buffer should be 2x'input_len' + 7, just to be safe.
 *	output_size	- (INPUT) How many bytes 'output' can hold
 *
 * Return value:
 *	   -1		- Any error (including 'output' being too small)
 *	 >= 0		- Length of the string written to 'output'.
 *
 * Notes:
 *	The output (in encoded_buffer) is a nul-terminated C string
 */
static ssize_t	base85_encode (const unsigned char *input, size_t input_len, char *output, size_t output_size) 
{
	char *	current_output;
	size_t 	i, j;
	size_t	s;
	unsigned char *	encoded_chars;

	if (!input || !output) 
		return -1; 

	/*
	 * Worst case: "<~" + 5 chars per (possibly partial) group of 4 + "~>" + nul
	 * Refuse to write anything if it might not fit.
	 */
	if (input_len > (SIZE_MAX - 5) / 2 || 
		output_size < 2 + ((input_len + 3) / 4) * 5 + 2 + 1)
	{
		if (output && output_size > 0)
			*output = 0;
		return -1;
	}

	encoded_chars = alloca(5);

	current_output = output;
	*current_output++ = '<'; 
	*current_output++ = '~';

	for (i = 0; i < input_len; )
	{
		unsigned	value = 0;
		size_t		num_bytes_in_group = 0;

		/*
		 * Read up to 4 bytes -- 
		 * This implicitly zero-fills extra bytes
		 */
		for (j = 0; j < 4; ++j) 
		{
			value <<= 8;
			if (i < input_len) {
				value += (unsigned)(unsigned char)input[i++];
				num_bytes_in_group++;
			}
		}

		/* As a special case, four nuls becomes 'z' */
		if (value == 0 && num_bytes_in_group == 4) 
		{
			*current_output++ = 'z';
			continue;
		}
		else
		{
			/* 
			 * Otherwise, convert this 32 bit value to 5 base-85 chars.
			 * We calculate 5 chars, even if this is a short set (we will
			 * truncate it at the bottom
			 */
			encoded_chars[4] = (value % 85) + '!';
			value /= 85;
			encoded_chars[3] = (value % 85) + '!';
			value /= 85;
			encoded_chars[2] = (value % 85) + '!';
			value /= 85;
			encoded_chars[1] = (value % 85) + '!';
			value /= 85;
			encoded_chars[0] = (value % 85) + '!';

			/* Copy only the chars we need to the output string */
			for (s = 0; s < num_bytes_in_group + 1; ++s)
				*current_output++ = encoded_chars[s];
		}
	}

	*current_output++ = '~';
	*current_output++ = '>';
	*current_output = 0;

	return current_output - output;
}

ENCODER(b85)
{
	return base85_encode((const unsigned char *)orig, orig_len, dest, dest_len);
}

/*
 * base85_decode -- Convert a C string with base85 data into a binary blob
 * Well, technically it's "ascii85", with the <~...~> wrapper.
 *
 * Arguments:
 *	encoded_string	- (INPUT) A C string with base85 wrapped data
 *	decoded_buffer	- (OUTPUT) A binary blob -- should be as big as 'encoded_string"
 *				Note -- **This is not nul terminated**.  You need to handle
 *				that as may be appropriate for your situation.
 *
 * Return value:
 *	-1		- Any error occurred (should do better)
 *	 0		- All is well
 *
 * Note:
 *	The first time I tried to do this, i "vibe coded" and gemini gave me a solution
 *	that used bit manipulation.  It never worked right, so I implemented the algorithm
 *	using straight arithmetic to rebase a number, like we were taught as youths.
 *	It's quite possible using multiply, divide, and modulous is slower than bit manips, 
 *	but at least I know this way is correct.
 */
static ssize_t	base85_decode (const char *input, unsigned char *output, size_t output_size) 
{
	const char *	current_input;
	unsigned char *	current_output;
	int 		char_count = 0, 
			extra = 0;;
	unsigned char *	decoded_chars;
	const unsigned char *	last_output_byte;

	if (!input || !output || output_size == 0)
		return -1;

	current_input = input;
	if (*current_input++ != '<' || *current_input++ != '~') 
		return -1; 

	decoded_chars = alloca(5);
	current_output = output;
	last_output_byte = output + (output_size - 1);

	while (*current_input)
	{
		char c;

		/*
		 * The "~>" trailer with no partial group pending means we're
		 * done.  (This happens when the data ends in a 'z' group,
		 * since 'z' leaves char_count at 0 -- for instance, any
		 * data that ends in four nul bytes.)  Without this, we would
		 * pad an empty group with five 'u's, write a bogus value,
		 * and then back up a byte (4 - extra, with extra == 5).
		 */
		if (*current_input == '~' && 
		    current_input[1] == '>' && 
		    char_count == 0)
			break;

		/* 
		 * If we reach the end of the string, just pretend
		 * we have 'u's as far as the eye can see.
		 */
		if (*current_input == '~' && current_input[1] == '>') 
			c = 'u', extra++;
		else
			c = *current_input++;

		/*
		 * If we see a 'z', decide what to do with it.
		 * Either it is a 0 + reset, or a failure.
		 */
		if (c == 'z' && char_count != 0)
			return -1;
		else if (c == 'z' && char_count == 0)
		{
			/* Don't let a run of z's write past the end of 'output' */
			if ((size_t)(current_output - output) + 4 > output_size)
				return -1;

			// Output 4 zero bytes
			*current_output++ = 0x00;
			*current_output++ = 0x00;
			*current_output++ = 0x00;
			*current_output++ = 0x00;
			continue;
		}
		else if (c < '!' || c > 'u')
			return -1; // Invalid Ascii85 character
		/* If it's a valid character, stash it in the accumulator */
		else
			decoded_chars[char_count++] = c - '!';

		/*
		 * Now when we have accumulated 5 characters,
		 * that is one "set" of 32 bits.
		 */
		if (char_count == 5) 
		{
			unsigned 	value;

			/* Convert them to a 32 bit value */
			value = (unsigned int)decoded_chars[0] * 85U * 85U * 85U * 85U +
				(unsigned int)decoded_chars[1] * 85U * 85U * 85U +
				(unsigned int)decoded_chars[2] * 85U * 85U +
				(unsigned int)decoded_chars[3] * 85U +
				(unsigned int)decoded_chars[4];

			/* 
			 * Then convert the 32 bit value back to 4 bytes.
			 * We use division here because I don't trust endian
			 * issues with bit manipulations.
			 */
			if (current_output + 3 <= last_output_byte)
				current_output[3] = value % 256U;
			value /= 256U;
			if (current_output + 2 <= last_output_byte)
				current_output[2] = value % 256U;
			value /= 256U;
			if (current_output + 1 <= last_output_byte)
				current_output[1] = value % 256U;
			value /= 256U;
			if (current_output <= last_output_byte)
				current_output[0] = value;

			/*
			 * If this is the final set in the string, 
			 * then we might need to truncate the output
			 * a little bit early.
			 */
			if (*current_input == '~' && current_input[1] == '>') 
			{
				/* XXX Not sure about this */
				current_output += (4 - extra);
				break;
			}

			/* If it's not the final set of the string, then continue on... */
			current_output += 4;
			char_count = 0;
			extra = 0;
		}
	}

	/*
	 * Return the number of bytes we wrote.  The per-byte checks above
	 * kept us from writing off the end, but 'current_output' kept
	 * advancing, so the input was too big for 'output'.  Call that an
	 * error rather than returning a length bigger than the buffer.
	 */
	if (current_output < output ||
			(size_t)(current_output - output) > output_size)
		return -1;

	return current_output - output;
}

DECODER(b85)
{
	return base85_decode(orig, (unsigned char *)dest, dest_len);
}


/**********************************************/

/*
 * RFC1459 messages are ALMOST 8-bit clean.
 * However, the RFC1459 syntax reserves these three characters, which may not be
 * used in the payload of any message
 *	\r 	- return
 *	\n	- newline
 *	\0	- nul
 *
 * IRC II has always supported "CTCP ENCODING" which is a serde that allows you to create an 
 * 8 bit transport layer over RFC1459 messages.  It does this by reserving two additional
 * characters:
 *	\a	- ctcp delim
 *	\	- ctcp quote
 *
 * CTCP encoding thus encodes 8 bit clean data into a format which may be used as an 
 * RFC1459 message by making the following transformations
 *
 * 	Input Byte		Output Bytes
 *	-----------------	-----------------------------
 *	0x0d   (\r)		0x5c 0x72	("\" + "r")
 *	0x0a   (\n)		0x5c 0x6e	("\" + "n")
 *	0x00   (\0)		0x5c 0x30	("\" + "0")
 *	0x5c   (\\)		0x5c 0x5c	("\" + "\")
 *	0x01   (\a)		0x5c 0x61	("\" + "a"}
 *
 * All CTCP messages are expected to be CTCP encoded.  eg:
 *     PRIVMSG <target> :\001<ctcp encoded message>\001\r\n
 * Regretably, most clients don't support that.
 *
 * Some non-IRC servers (such as ircv3) have it in their mind to censor messages
 * which do not comply with some other regime (such as well-formed utf-8 sequences).
 * For those chat systems, you'd need to use another serde, that outputs utf-8 
 * sequences -- in the future CTCP may support base85 messages.  Maybe.
 */
ENCODER(ctcp)
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
	{
		if (!orig)
			yell("ctcp_encoder: orig is NULL");
		if (!dest)
			yell("ctcp_encoder: dest is NULL");
		if (dest_len == 0)
			yell("ctcp_encoder: dest_len == 0");
                return -1;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
	    switch (orig[orig_i])
	    {
		case CTCP_DELIM_CHAR:
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    if (dest_i < dest_len) dest[dest_i++] = 'a';
		    break;
		case '\n':
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    if (dest_i < dest_len) dest[dest_i++] = 'n';
		    break;
		case '\r':
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    if (dest_i < dest_len) dest[dest_i++] = 'r';
		    break;
		case CTCP_QUOTE_CHAR:
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    break;
		case '\0':
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		    if (dest_i < dest_len) dest[dest_i++] = '0';
		    break;
		default:
		    if (dest_i < dest_len) dest[dest_i++] = orig[orig_i];
		    break;
	    }
	}

	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

DECODER(ctcp)
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (!*orig)
	{
		*dest = 0;
		return 0;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
	    if (orig[orig_i] == CTCP_QUOTE_CHAR)
	    {
		/* A \ at the end of a CTCP has no defined behavior */
		if (orig_i + 1 >= orig_len)
			break;

		orig_i++;
		if (orig[orig_i] == CTCP_QUOTE_CHAR) {
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_QUOTE_CHAR;
		} else if (orig[orig_i] == 'a') {
		    if (dest_i < dest_len) dest[dest_i++] = CTCP_DELIM_CHAR;
		} else if (orig[orig_i] == 'n') {
		    if (dest_i < dest_len) dest[dest_i++] = '\n';
		} else if (orig[orig_i] == 'r') {
		    if (dest_i < dest_len) dest[dest_i++] = '\r';
		} else if (orig[orig_i] == '0') {
		    if (dest_i < dest_len) dest[dest_i++] = '\0';
		} else {
		    if (dest_i < dest_len) dest[dest_i++] = orig[orig_i];
		}
	    }
	    else
	        if (dest_i < dest_len) dest[dest_i++] = orig[orig_i];
	}

	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

ENCODER(null)
{
	size_t	orig_i, dest_i;

        if (!orig || !dest || dest_len == 0)
                return -1;

	if (!*orig)
	{
		*dest = 0;
		return 0;
	}

	if (orig_len == 0)
		orig_len = strlen(orig);
	dest_i = 0;
	for (orig_i = 0; orig_i < orig_len; orig_i++)
	{
	    if (dest_i < dest_len)
		dest[dest_i++] = orig[orig_i];
	}
	if (dest_i >= dest_len)
		dest_i = dest_len - 1;
	dest[dest_i] = 0;
        return dest_i;
}

ENCODER(all)
{
	char	*all_xforms;

        if (!dest || dest_len == 0)
                return -1;

	all_xforms = valid_transforms();
	strlcpy(dest, all_xforms, dest_len);
	new_free(&all_xforms);
	return strlen(dest);
}

/*
 * sha256_digest -- Return the SHA256 digest of a binary blob
 *
 * Arguments:
 *	type		- Must always be NULL.  Unused for now.
 *	hexstr		- (INPUT) 1 if you want the digest in hex digits (output must be 66 bytes); 
 *			          0 if you want it straight (output must be 34 bytes)
 *				  Both cases allow for 2 extra bytes (don't ask)
 *	input		- (INPUT) A binary blob
 *	inputlen	- (INPUT) The size of 'input'
 *	output		- (OUTPUT) Where to put the digest
 *	outputlen	- (INPUT) how big 'output' is.  See 'hexstr'
 *
 * Return value:
 *	NULL		- Something went wrong
 *			  - 'type' had an unsupported value
 *			  - OpenSSL objected to something or another
 *	output		- The parameter 'output' is returned on success.
 */
char *  sha256_digest (const char *type, int hexstr, const char *input, size_t inputlen, char *output, size_t outputlen)
{
	unsigned char *	local_output;
	unsigned int	local_output_len;
	char *		s;
	EVP_MD_CTX *	ctx_;
	unsigned int	i;

	if (type != NULL)
		return NULL;
	if ((ctx_ = EVP_MD_CTX_new()) == NULL)
		return NULL;
	if (!EVP_DigestInit_ex(ctx_, EVP_sha256(), NULL))
		return NULL;
	if (!EVP_DigestUpdate(ctx_, input, inputlen))
		return NULL;

	local_output = alloca(EVP_MAX_MD_SIZE);
	local_output_len = 0;
	if (!EVP_DigestFinal_ex(ctx_, local_output, &local_output_len))
		return NULL;
	EVP_MD_CTX_free(ctx_);

	for (s = output, i = 0; i < local_output_len; i++)
	{
		if (hexstr)
		{
			if (s - output >= (ptrdiff_t) outputlen - 3)	
				return output;
			hex256(local_output[i], &s);
		}
		else
		{
			if (s - output >= (ptrdiff_t) outputlen - 2)
				return output;
			*s++ = local_output[i];
			*s = 0;	
		}
	}
	return output;
}

ENCODER(sha256)
{
        if (!orig || !dest || dest_len == 0)
                return -1;

	sha256_digest(NULL, 1, orig, orig_len, dest, dest_len);
	return strlen(dest);
}

/*********************************************************************************/
ssize_t iconv_list_size = 0;
struct Iconv_stuff **iconv_list = NULL;

int	my_iconv_open (iconv_t *forward, iconv_t *reverse, const char *stuff2)
{
	size_t 	pos, 
		len;
	char 	*stuff, 
		*fromcode, 
		*tocode, 
		*option, 
		*tmp;
	int	size;

	stuff = LOCAL_COPY(stuff2);
	size = strlen(stuff) + 1;
	tmp = alloca(size);
	len = strlen(stuff);
	for (pos = 0; pos < len && stuff[pos] != '/'; pos++);
	if (stuff[pos] != '/')
	{
		debug(DEBUG_UNICODE, "Unicode debug: Incomplete encoding information: %s", stuff);
		return 1;
	}
	stuff[pos] = '\0';
	fromcode = stuff;
	tocode = stuff + (pos + 1);

	for (;pos<len && stuff[pos] != '/'; pos++);

	if (stuff[pos] == '/')
	{
		stuff[pos] = '\0';
		option = stuff + (pos + 1);
	}
	else
		option = NULL;
	
	/* forward: tocode (+option), fromcode*/
	if (forward)
	{
		strlcpy(tmp, tocode, size);
		if (option)
		{
			len = strlen(tocode);
			tmp[len] = '/';
			tmp[len + 1] = '\0';
			strlcpy(tmp + len + 1, option, size - len - 1);
		}
		if ((*forward = iconv_open(tmp, fromcode)) == (iconv_t) (-1))
		{
			debug(DEBUG_UNICODE, "Unicode debug: my_iconv_open() fwd: iconv_open(%s, %s) failed.",
					tmp, fromcode);
			return 1;
		}

	}
	/* reverse: fromcode (+option), tocode*/
	if (reverse)
	{
		strlcpy(tmp, fromcode, size);
		if (option)
		{
			len = strlen(fromcode);
			tmp[len] = '/';
			tmp[len +1] = '\0';
			strlcpy(tmp + len + 1, option, size - len - 1);
		}
		if ((*reverse = iconv_open(tmp, tocode)) == (iconv_t) (-1))
		{
			debug(DEBUG_UNICODE, "Unicode debug: my_iconv_open() rev: iconv_open(%s, %s) failed.",
					tmp, tocode);
			return 1;
		}
	}
	return 0;
}

ENCODER(iconv)
{
	size_t	orig_left = orig_len, 
		dest_left = dest_len, 
		close_it = 1;
	int	id;
	char 	*dest_ptr;
	char 	*orig_ptr;
	iconv_t encodingx;

        if (!orig || !dest || dest_len == 0)
                return -1;

	dest_ptr = dest;

	/* 
	 * Older iconv()s (especially FreeBSD's) expect the 2nd argument
	 * to iconv() to be (const char **), but Issue 6+ requires it to 
	 * be (char **), and these cannot be reconciled through a cast, 
	 * so I chose to have non-standard iconv() incur the warning.
	 *
	 * The xform subsystem requires all inputs to be treated
	 * as const, so as a special case, I cast away the cast for
	 * iconv because i trust it to behave itself.
	 *
	 * If you read the rationale in Issue 6: 
	 * https://pubs.opengroup.org/onlinepubs/9799919799/
	 * you see it says that 'orig_ptr' is actually considered to
	 * be a (void *) (ie, it's not a C string), but a binary blob.
	 * ISO C does not permit (void **), and it does permit (char *)
	 * to be used as a proxy for (void *), so the obvious solution
	 * is to require it to be a (char **).  But since it does not
	 * change anything, I don't know why they didn't const it.
	 */
	orig_ptr = (char *)(intptr_t)orig;

	if ((*(const char *)meta) == '+' || (*(const char *)meta) == '-')
	{
		if (strlen((const char *)meta) <= 1)
			return 0;
		id = (size_t) strtol((const char *)meta +1, NULL, 10);
		if (id >= 0 && id < iconv_list_size && iconv_list[id] != NULL)
		{
			if ((*(const char *)meta) == '+')
			{
				if (iconv_list[id]->forward == NULL)
				{
					debug(DEBUG_UNICODE, "Unicode debug: iconv_recoder(): iconv identifier: %i has no forward", id);
					return 0;
				}
				encodingx = iconv_list[id]->forward;
			}
			else
			{
				if (iconv_list[id]->reverse == NULL)
				{
					debug(DEBUG_UNICODE, "Unicode debug: iconv_recoder(): iconv identifier: %i has no reverse", id);
					return 0;
				}
				encodingx = iconv_list[id]->reverse;
			}
			close_it = 0;
		}
		else
		{
			debug(DEBUG_UNICODE, "Unicode debug: iconv_recoder(): no such iconv identifier: %i", id);
			return 0;
		}
	}
	else
	{
		if (my_iconv_open(&encodingx, NULL, (const char *) meta))
			return 0;
	}

	/* Stuff seems to be working... */
	while (iconv(encodingx, &orig_ptr, &orig_left, &dest_ptr, &dest_left) == (size_t)-1)
	{
		/* I *THINK* this is a hack. */
		if ((errno == EINVAL || errno == EILSEQ) && orig_left > 0)
		{
			orig_ptr++;
			orig_left--;
			continue;
		}
		break;
	}
	if (close_it)
	{
#if 0
		/* 
		 * Issue 6 says that "the application [must] ensure that [...] the output buffer
		 * is returned to its initial shift state when the conversion is copmleted,
		 * This can be accomplished by calling iconv() with inbuf as a null pointer, 
		 * [...] before calling iconv_close().
		 */
		iconv(encodingx, NULL, &orig_left, &dest_ptr, &dest_left);
#endif
		iconv_close(encodingx);
	}
	return dest_len - dest_left;
}

struct Transformer
{
	int		refnum;
	const char *	name;
	int		takes_meta;
	int		recommended_size;
	int		recommended_overhead;
	ssize_t		(*encoder) (const char *, size_t, const void *, size_t, char *, size_t);
	ssize_t		(*decoder) (const char *, size_t, const void *, size_t, char *, size_t);
};

struct Transformer default_transformers[] = {
{	0,	"URL",		0, 3, 8,	url_encoder,	url_decoder	},
{	0,	"ENC",		0, 2, 8,	enc_encoder,	enc_decoder	},
{	0,	"LEN",		0, 1, 0,	len_encoder,	len_encoder	},
{	0,	"B64",		0, 2, 8,	b64_encoder,	b64_decoder	},
{	0,	"B85",		0, 2, 8,	b85_encoder,	b85_decoder	},
{	0,	"CTCP",		0, 2, 8,	ctcp_encoder,	ctcp_decoder	},
{	0,	"NONE",		0, 1, 8,	null_encoder,	null_encoder	},
{	0,	"SHA256",	0, 0, 66,	sha256_encoder, sha256_encoder	},
{	0,	"ICONV",	1, 4, 16,	iconv_encoder,  iconv_encoder	},
{	0,	"ALL",		0, 0, 256,	all_encoder,	all_encoder	},
{	-1,	NULL,		0, 0, 0,	NULL,	  	NULL		}
};

	int		max_transform;
	int		max_number_of_transforms = 256;
struct Transformer	transformers[256];		/* XXX */
	int		NONE_xform, 
			URL_xform, 
			ENC_xform, 
			B64_xform;
	int		CTCP_xform, 
			SHA256_xform,
			B85_xform;

/*
 * transform_string -- Transform some bytes from one form into another form
 *
 * Args:
 *  'type'	- The type of transformation.  You must fetch this value by
 *		  calling lookup_transform().
 *  'encoding'	- 0 for "decoding" : The input is encoded in the 'type' and
 *			you need to recover the original data
 *		  1 for "encoding" : The input is raw data and you need it
 *			to be encoded in 'type'.
 *  'meta'	- A word separated list of meta argument(s) required by the
 *		  transform.  May be NULL if the transform doesn't require 
 *		  an argument.
 *		  Example:  Encryption require a password argument, so you 
 *			    would pass it here.  
 *		  Note: No transforms currently require multiple arguments
 *		        so there are no examples I can give for that, but it
 *		        is definitely supported for future use.
 *  'orig_str'	- The data to be transformed
 *  'orig_str_len' - The number of bytes in 'orig_str' to transform.
 *		     Note: This function does not work on C strings, so if you
 *		        pass in a C string you have to tell it how long it is!
 *  'dest_str'	   - Where to put the transformed string (output)
 *  'dest_str_len' - How many bytes 'dest_str' has.
 *		     Note: If 'dest_str' isn't big enough to hold all of the
 *		           transformed output, it will be truncated. 
 *
 * Returns:
 *	Returns 0 if 'type' is not a valid transform.
 *	Returns the return value of the transform, which should be the
 *		number of bytes written to 'dest_str'.
 */
size_t	transform_string (int type, int encodingx, const char *meta, const char *orig_str, size_t orig_str_len, char *dest_str, size_t dest_str_len)
{
	int	x;
	int	meta_len;

	meta_len = meta ? strlen(meta) : 0;

	*dest_str = 0;
	for (x = 0; transformers[x].name; x++)
	{
	    if (transformers[x].refnum == type)
	    {
		if (encodingx == XFORM_ENCODE)
			return transformers[x].encoder(orig_str, orig_str_len, meta, meta_len, dest_str, dest_str_len);
		else if (encodingx == XFORM_DECODE)
			return transformers[x].decoder(orig_str, orig_str_len, meta, meta_len, dest_str, dest_str_len);
		else
		{
			syserr(FROMSERV, "transform_string: type [%d], encodingx [%d], is not %d or %d",
				type, encodingx, XFORM_ENCODE, XFORM_DECODE);
			return 0;
		}
	    }
	}
	return 0;
}

/*
 * transform_string_dyn -- a more pleasant front end to transform_string
 *
 * Args:
 *  'type'	   - The string transformation you want to use.
 *		     For now we only support non-encryption transforms.
 *		     You should prefix with + to encode, - to decode.
 *  'orig_str'	   - The string you want to transform
 *  'orig_str_len' - The number of bytes of 'orig_str' to transform
 *		     If this value is 0, then will do a strlen(orig_str)
 *  'dest_str_len' - If non-NULL, the number of bytes written to return value.
 *			THIS IS NOT THE SAME AS THE MALLOC() SIZE!
 *			We don't return that.  We could, though...
 *
 * Return value:
 *  Returns the transformed buffer.  
 *  Return value may or may not be nul terminated depending on the transform!
 *  You *MUST* new_free() the return value later.
 */
char *	transform_string_dyn (const char *type, const char *orig_str, size_t orig_str_len, size_t *my_dest_str_len)
{
	char *	dest_str;
	size_t	dest_str_len;
	int	transform, numargs;
	int	expansion_size, expansion_overhead;
	int	direction;
	int	retval;

	if (*type == '-')
	{
		direction = XFORM_DECODE;
		type++;
	}
	else if (*type == '+')
	{
		direction = XFORM_ENCODE;
		type++;
	}
	else
		direction = XFORM_ENCODE;

	if (orig_str_len == 0)
		orig_str_len = strlen(orig_str);

	if ((transform = lookup_transform(type, &numargs, 
				&expansion_size, &expansion_overhead)) == -1)
	{
		yell("Invalid transform: [%s] to transform_string_dyn", type);
		return NULL;
	}

	dest_str_len = orig_str_len * expansion_size + expansion_overhead;
	if (dest_str_len == 0)
	{
		yell("Transform [%s] on a string of size [%ld] resulted in "
		     "an invalid destination size of [%ld].  Refusing to "
		     " transform.  Sorry!", 
			type, (long)orig_str_len, (long)dest_str_len);
		if (my_dest_str_len)
			*my_dest_str_len = orig_str_len;
		return malloc_strdup(orig_str);
	}

	dest_str = new_malloc(dest_str_len);
	retval = transform_string(transform, direction, NULL, 
				  orig_str, orig_str_len, 
				  dest_str, dest_str_len);

	if (retval <= 0)	/* It failed */
	{
		yell("Transform [%s] failed to transform string [%s] (%ld bytes) (returned %d)", 
			type, orig_str, (long)orig_str_len, retval);
		new_free(&dest_str);
		if (my_dest_str_len)
			*my_dest_str_len = 0;
		return NULL;
	}

	if (my_dest_str_len)
		*my_dest_str_len = retval;
		/* *my_dest_str_len = dest_str_len; */	/* This was the old value */
	return dest_str;
}

int	lookup_transform (const char *str, int *numargs, int *expansion_size, int *expansion_overhead)
{
	int	x = 0;

	for (x = 0; transformers[x].name; x++)
	{
		if (!my_stricmp(transformers[x].name, str))
		{
			*numargs = transformers[x].takes_meta;
			*expansion_size = transformers[x].recommended_size;
			*expansion_overhead = transformers[x].recommended_overhead;
			return transformers[x].refnum;
		}
	}
	return -1;
}

char *	valid_transforms (void)
{
	int	x = 0;
	char *	retval = NULL;

	for (x = 0; transformers[x].name; x++)
		malloc_strcat_word(&retval, space, transformers[x].name, DWORD_NO);
	return retval;
}

static int	register_transform (const char *name, int takes_meta, int expansion_size, int expansion_overhead, ssize_t (*encoder)(const char *, size_t, const void *, size_t, char *, size_t), ssize_t (*decoder)(const char *, size_t, const void *, size_t, char *, size_t))
{
	int	i;

	for (i = 0; i < max_number_of_transforms; i++)
	{
		if (transformers[i].refnum == -1)
		{
			transformers[i].refnum = i;
			transformers[i].name = malloc_strdup(name);
			transformers[i].takes_meta = takes_meta;
			transformers[i].encoder = encoder;
			transformers[i].decoder = decoder;
			transformers[i].recommended_size = expansion_size;
			transformers[i].recommended_overhead = expansion_overhead;
			return i;
		}
	} 
	return -1;
}

/* I do not currently have any use cases for unregistering a transform */
#if 0
static int	unregister_transform (int i)
{
	/* We don't change 'refnum' so this entry doesn't get re-used! */
	/* The warning generated here is intentional */
	new_free((char **) &transformers[i].name);
	transformers[i].takes_meta = 0;
	transformers[i].encoder = NULL;
	transformers[i].decoder = NULL;
	return i;
}
#endif

void	init_transforms (void)
{
	int	i = 0;
	int	numargs;
	int	d1, d2;

	for (i = 0; i < max_number_of_transforms; i++)
	{
		transformers[i].refnum = -1;
		transformers[i].name = NULL;
		transformers[i].takes_meta = 0;
		transformers[i].recommended_size = 0;
		transformers[i].recommended_overhead = 0;
		transformers[i].encoder = NULL;
		transformers[i].decoder = NULL;
	}

	for (i = 0; default_transformers[i].name; i++)
	{
		register_transform(default_transformers[i].name,
				   default_transformers[i].takes_meta,
				   default_transformers[i].recommended_size,
				   default_transformers[i].recommended_overhead,
				   default_transformers[i].encoder,
				   default_transformers[i].decoder);
	}

	NONE_xform = lookup_transform("NONE", &numargs, &d1, &d2);
	URL_xform = lookup_transform("URL", &numargs, &d1, &d2);
	ENC_xform = lookup_transform("ENC", &numargs, &d1, &d2);
	B64_xform = lookup_transform("B64", &numargs, &d1, &d2);
	B85_xform = lookup_transform("B85", &numargs, &d1, &d2);
	CTCP_xform = lookup_transform("CTCP", &numargs, &d1, &d2);
	SHA256_xform = lookup_transform("SHA256", &numargs, &d1, &d2);
}


/* 
 * num_code_points(s) returns the number of code points in string s.
 * However, if it "chokes" on one (1) sequence it mistakes for a code point,
 * it returns this code point's index number negatively. 
 * If the string doesn't end up "matching" (code points pluss
 * trailing bytes should count up to the length of the string), nil (0)
 * is returned.
 */
int	num_code_points(const char *i)
{
	/*
	 * I apologise the extensive use of one letter variables.
	 * 'n' indexes current character of 'input'.
	 * 'l' is the length of 'input'.
	 * 't' is a temporary variable used to indicate number of
	 * 	trailing bytes in a sequence.
	 * 'v' is the number of valid first bytes..
	 * 'd' is the total of trailing bytes.
	 * 's' is the total of seven bit bytes.
	 */

	int n = 0, l, t = 0, v = 0, d = 0, s = 0;
	l = strlen (i);
	
	for (n = 0; n < l; n++)
	{
		if (t)
		{
			if (((i[n] & (1 << 7)) && !(i[n] & (1 << 6))))
			{
				t--;
				continue;
			}
			return (s + v) * -1;
		}
		/* This is not an eight bit character. */
		if (!(i[n] & (1 << 7)))
		{
			s++;
			continue;
		}
		
		/* This is most presumably the first byte of a sequence. */
		v++;
	
		/* 
		 * I was thinking of doing this in a for (...;...;...) manner,
		 * but as a matter of fact, this is *probably* somewhat
		 * better.
		 */
		if (!(i[n] & (1 << 6))) t = 0;
		else if (!(i[n] & (1 << 5))) t = 1;
		else if (!(i[n] & (1 << 4))) t = 2;
		else if (!(i[n] & (1 << 3))) t = 3;
		else if (!(i[n] & (1 << 2))) t = 4;
		else if (!(i[n] & (1 << 1))) t = 5;
		else
		{
			/* Invalid. 1111 1111 is not a good first byte. */
			return 0;
		}
		d += t;
	}

	/* At this juncture, d + v should be l. */
	if (s + d + v != l)
		return 0;
	return v + s;
}

ssize_t	findchar_honor_escapes (const char *source, int delim)
{
	const char *p;

	for (p = source; *p; p++)
	{
		if (*p == '\\' && p[1])
			p++;
		else if (*p == delim)
			break;
	}

	if (*p)
		return p - source;
	else
		return -1;
}

/*
 * recode_with_iconv -- copy and iconv convert a string
 * Arguments:
 *	from 	- The encoding of (*data)
 *		  IF NULL: error (returns 0)
 *	to	- The encoding you wish (*data) would be
 *		  IF NULL: "UTF-8" will be used.
 *	data	- A pointer to *MALLOCED SPACE*
 *		  The input value of (*data) _may be free'd_.
 *		  The return value of (*data) _must be free'd_.
 *		  IF NULL: error (returns 0)
 *	numbytes - A pointer to an integer of how big (*data) is. 
 *		   Only (*numbytes) of (*data) will be converted!
 *		   The value of (*numbytes) will change if (*data) is changed.
 *		   IF NULL: error (returns 0)
 * Return Value:
 *	0	- No changes were made (because of error)
 *	>0	- The number of bytes in the output string
 *
 * Inspired liberally by howl's iconv support above.
 */
int	recode_with_iconv (const char *from, const char *to, char **data, size_t *numbytes)
{
	iconv_t	iref;
	char *	dest_ptr = NULL;
	size_t	dest_left;
	size_t	dest_size;
	char *	work_data;
	char *	retstr = NULL;

	/*
	 * Some sanity checks!
	 */
	if (!from)
		return 0;	/* Don't change anything */
	if (!numbytes || !*numbytes)
		return 0;
	if (!data || !*data)
		return 0;

	if (!my_stricmp(from, "CP437_BUILTIN"))
	{
		size_t 	dd_len = 0;
		retstr = cp437_to_utf8(*data, *numbytes, &dd_len);
		*numbytes = dd_len;
	}
	else
	{
		if (!to)
			to = "UTF-8";	/* For now, convert to UTF8 is the default */

		/*
		 * So iconv(3) says I need to create an iconv_t with iconv_open
		 */
		if ((iref = iconv_open(to, from)) == (iconv_t)-1)
		{
			yell("Iconv_open %s/%s failed; %s",
				to, from, strerror(errno));
			return 0;	/* Don't change anything */
		}

		dest_size = *numbytes;
		dest_left = *numbytes;
		RESIZE(retstr, char, dest_size);
		if (!retstr)
			return 0;		/* Oh hush, clang */

		work_data = *data;
		dest_ptr = retstr;

		while (iconv(iref, &work_data, numbytes, &dest_ptr, &dest_left) == (size_t)-1)
		{
			/* I *THINK* this is a hack. */ 
			if ((errno == EINVAL || errno == EILSEQ) && *numbytes > 0)
			{
				work_data++;
				(*numbytes)--;
				continue;
			}

			if (dest_left < 8)
			{
				size_t	offset;
				/* Clang static says retstr is NULL but i don't agree */
				offset = dest_ptr - retstr;

				dest_size += 64;
				dest_left += 64;
				RESIZE(retstr, char, dest_size);
				dest_ptr = retstr + offset;
				continue;
			}

			break;
		}
#if 0
		/* Issue 6 requires this (see comment above) */
		iconv(encodingx, NULL, &numbytes, &dest_ptr, &dest_left);
#endif
		iconv_close(iref);
		*numbytes = (dest_size - dest_left);

		/*
		 * Always leave a nul after the converted bytes (not counted
		 * in *numbytes), in case iconv() stopped early or the input
		 * didn't include one.
		 */
		if (dest_left == 0)
		{
			size_t  offset;

			offset = dest_ptr - retstr;
			dest_size++;
			RESIZE(retstr, char, dest_size);
			dest_ptr = retstr + offset;
		}
		*dest_ptr = 0;
	}

	new_free(data);
	*data = retstr;
	return (*numbytes);
}

/*
 * recode_with_iconv_t -- copy and iconv convert a string.
 * Arguments:
 *	iref	- An (iconv_t) for your conversion.
 *	data	- A pointer to *MALLOCED SPACE*
 *		  The input value of (*data) _may be free'd_.
 *		  The return value of (*data) _must be free'd_.
 *		  IF NULL: error (returns 0)
 *	numbytes - A pointer to an integer of how big (*data) is. 
 *		   Only (*numbytes) of (*data) will be converted!
 *		   The value of (*numbytes) will change if (*data) is changed.
 *		   IF NULL: error (returns 0)
 * Return Value:
 *	0	- No changes were made (because of error)
 *	>0	- The number of bytes in the output string
 *
 * Inspired liberally by howl's iconv support above.
 */
int	recode_with_iconv_t (iconv_t iref, char **data, size_t *numbytes)
{
	char *	dest_ptr = NULL;
	size_t	dest_left = 0;
	size_t	dest_size = 0;
	char *	work_data;
	char *	retstr = NULL;

	/*
	 * Some sanity checks!
	 */
	if (!numbytes || !*numbytes)
		return 0;
	if (!data || !*data)
		return 0;

	dest_size = *numbytes;
	dest_left = *numbytes;
	RESIZE(retstr, char, dest_size);
	if (!retstr)
		return 0;		/* Oh hush, clang */

	work_data = *data;
	dest_ptr = retstr;

        while (iconv(iref, &work_data, numbytes, &dest_ptr, &dest_left) == (size_t)-1)
        {
                /* I *THINK* this is a hack. */ 
                if ((errno == EINVAL || errno == EILSEQ) && *numbytes > 0)
                {
                        work_data++;
                        (*numbytes)--;
                        continue;
                }

		if (dest_left < 8)
		{
			size_t	offset;
			/* clang-scan says 'retstr' is NULL here but i don't see how */
			offset = dest_ptr - retstr;

			dest_size += 64;
			dest_left += 64;
			RESIZE(retstr, char, dest_size);
			dest_ptr = retstr + offset;
			continue;
		}

                break;
        }

	/*
	 * Callers treat the result as a C string.  Normally the input's
	 * trailing nul gets converted too, but if iconv() stopped early
	 * it wouldn't have been.  So always terminate it (without counting
	 * it in *numbytes).
	 */
	if (dest_left == 0)
	{
		size_t  offset;

		offset = dest_ptr - retstr;
		dest_size++;
		dest_left++;
		RESIZE(retstr, char, dest_size);
		dest_ptr = retstr + offset;
	}
	*dest_ptr = 0;
	new_free(data);
	*data = retstr;
	*numbytes = (dest_size - dest_left);
	return (*numbytes);
}

/*
 * ucs_to_utf8 -- Convert a single unicode code point into a utf8 string.
 *
 * Arguments:
 *	key	- A single unicode code point.  Ideally something returned
 *		  by next_code_point().
 *	utf8str	- A buffer to write the string into.  At least 6 bytes big.
 *	utf8strsiz - The size of utf8str - should be at least 6.
 *
 * Returns:
 *	  0	- Nothing was written (because the output buffer was too small)
 *		  You might as well consider this an error.
 *	> 0	- The number of bytes written to 'utf8str' 
 *		  **BUT NOT INCLUDING THE TRAILING NUL WHICH IS ALSO WRITTEN.**
 */
int	ucs_to_utf8 (uint32_t key, char *utf8str_, size_t utf8strsiz)
{
	unsigned char *utf8str = (unsigned char *)utf8str_;

	if (key <= 0x007F)
	{
		if (utf8strsiz < 2)
		{
			*utf8str = 0;
			return 0;
		}
		utf8str[0] = key;
		utf8str[1] = 0;
		return 1;
	}

	else if (key <= 0x07FF)
	{
		if (utf8strsiz < 3)
		{
			*utf8str = 0;
			return 0;
		}
		utf8str[0] = key / 64 + 192;
		utf8str[1] = key % 64 + 128;
		utf8str[2] = 0;
		return 2;
	}

	else if (key <= 0xD7FF || (key >= 0xE000 && key <= 0xFFFF))
	{
		if (utf8strsiz < 4)
		{
			*utf8str = 0;
			return 0;
		}
		utf8str[0] = key / 4096 + 224;
		utf8str[1] = (key % 4096) / 64 + 128;
		utf8str[2] = key % 64 + 128;
		utf8str[3] = 0;
		return 3;
	}

	else
	{
		if (utf8strsiz < 5)
		{
			*utf8str = 0;
			return 0;
		}
		utf8str[0] = key / 262144 + 240;
		utf8str[1] = (key % 262144) / 4096 + 128;
		utf8str[2] = (key % 4096) / 64 + 128;
		utf8str[3] = key % 64 + 128;
		utf8str[4] = 0;
		return 4;
	}
}

/*
 * strext2 - Remove (and return) the middle part of a buffer
 *
 * Arguments:
 *	cut	- (INPUT-OUTPUT) A pointer to new_malloc()ed memory, or a pointer to NULL.
 *		  THE INPUT VALUE BELONGS TO THIS FUNCTION - IT WILL BE NEW_FREE()D.
 *		  THE OUTPUT VALUE BELONGS TO YOU - YOU MUST NEW_FREE() IT.
 *	buffer	- (INPUT-OUTPUT) A C string to be sliced and diced
 *		  THE STRING WILL BE MODIFIED BUT STILL BELONGS TO YOU.
 *		  *** Important! *** It _must_ be a nul-terminated C string.
 *	part2	- (INPUT) The first byte in buffer to be removed
 *	part3	- (INPUT) The first byte in buffer NOT to be removed
 *
 * This function will remove the (part2)th through (part3-1)th bytes in 
 * (buffer).  This substring will be malloc_strcpy()d into (*cut).
 * (Buffer) will be changed so that the byte after (part2-1) will be (part3).
 * 
 * Example:
 *   Input:
 *	Buffer:		zero one two three four
 *	part2: (5)           ^
 *	part3: (13)                  ^
 *
 *   Output:
 *	Buffer:		zero three four
 *	(*cut):		one two 
 */
int	strext2 (char **cut, char *buffer, size_t part2, size_t part3)
{
	char 	*p, *s;
	size_t	buflen;
	ssize_t	newlen;

	if (part3 <= part2)
		return 0;		/* Nothing to extract */

	buflen = strlen(buffer);	/* XXX Should be passed in as param */
	if (part2 > buflen)
		return 0;		/* Nothing to extract */
	if (part3 > buflen)
		part3 = buflen;		/* Stop at end of string */

	/* Copy the cut part */
	newlen = (ssize_t)(part3 - part2 + 1);

	RESIZE(*cut, char, newlen);
	p = *cut;
	s = buffer + part2;
	while (s < buffer + part3)
		*p++ = *s++;
	*p++ = 0;

	/* Eliminate the cut part */
	p = buffer + part2;
	s = buffer + part3;
	while (*s)
		*p++ = *s++;
	*p++ = 0;

	return 0;
}


/*
 * invalid_utf8str - Test whether a string is valid utf8 string (or not)
 *
 * Arguments:
 *	utf8str	- A string to be tested for utf8-ness.  Must be nul terminated
 *		  IF THIS STRING ENDS WITH AN INCOMPLETE PARTIAL UTF8 SEQUENCE
 *		  THE INCOMPLETE PARTIAL SEQUENCE WILL BE TRIMMED.  This 
 *		  trimming is not considered a 'defect'.  This is to handle
 *		  strings that were truncated blindly by ircd or whatnot.
 *	utf8strsiz - The number of bytes to be tested.
 *
 * Return Value:
 *	0	(Success) The utf8str is well formed -- no defects found
 *	>0	(Failure) The number of bytes that were not part of a 
 *			  valid utf8 string.
 */
int	invalid_utf8str (char *utf8str)
{
	char *s;
	int	code_point;
	int	errors = 0;
	int	count = 0;
	ptrdiff_t	offset;

	s = utf8str;
	while ((code_point = next_code_point2(s, &offset, 0)))
	{
		/* The next byte did not start a utf8 code point */
		if (code_point < 0)
		{
			/* Did it start an incomplete utf8 code point? */
			int	x = partial_code_point(s);

			/* 
			 * If this is a partial/truncated code point:
			 *  - And we have previously seen valid utf8
			 *  - And we have not previously seen invalid utf8
			 * Then we assume this is a partial/truncated code
			 * point at the end of an otherwise valid string,
			 * and chop it off.
			 */
			if (x == 1 && count > 0 && errors == 0)
			{
				*s = 0;
				break;
			}
			else
			{
				errors++;
				s++;
			}
		}
		else
		{
			s += offset;

			/* 
			 * We count the number of non-ascii utf8 code points
			 * we've seen
			 */
			if (code_point > 127)
				count++;
		}
	}

	return errors;
}

/*
 * check_xdigit - Test whether a character is a valid hexadecimal digit.
 *
 * Arguments:
 *	digit - A single byte that might contain a hexadecimal digit.
 *		0 - 9	- Itself
 *		A - F	- 10 through 15
 *		a - f	- Also 10 through 15
 *
 * Return value:
 *	-1 	(failure) - "digit" is not a hexadecimal digit
 *	>= 0	(success) - "digit" represents the return value
 */
int	check_xdigit (char digit)
{
	if (digit >= '0' && digit <= '9')
		return digit - '0';
	else if (digit >= 'A' && digit <= 'F')
		return digit - 'A' + 10;
	else if (digit >= 'a' && digit <= 'f')
		return digit - 'a' + 10;
	else
		return -1;
}


/*
 *
 */
int	is_signal_valid (int signo)
{
	struct sigaction	sa;

	if (sigaction(signo, NULL, &sa) == 0) 
		return 1;
	else
	{
		/* The only interesting errno is EINVAL */
		return 0;
	}
}

/*
 * How do you convert a signal (SIGHUP, aka 1) 
 *      to a string like kill(8) uses? ("HUP") ?
 * 
 * 4.4BSD has 'const char * const sys_signame[]'.
 * NetBSD has 'strsignal()'
 * Solaris has 'sig2str()'
 * Linux has 'sigabbrev_np()'
 *
 * This is madness.  Regretably, we will have to build our own lookup table.
 * Often, programs build this as a static table at compile time, but that brings
 * in dependencies, so we generate it at boot-time.
 */
static  char *          signal_name[MY_SIG_MAX + 1];

void	init_signal_names (void)
{
	int	i;

	for (i = 1; i < MY_SIG_MAX; i++)
	{
		signal_name[i] = NULL;

/* XXX because clang objects to #x + 3 */
/* XXX and because gcc objects to &(#x + 3) */
#define SIGH(x, y) if (i == x && i <= MY_SIG_MAX && is_signal_valid(i)) malloc_strcpy(&(signal_name[i]), y);

#ifdef SIGABRT
		SIGH(SIGABRT, "ABRT")
#endif
#ifdef SIGALRM
		else SIGH(SIGALRM, "ALRM")
#endif
#ifdef SIGBUS
		else SIGH(SIGBUS, "BUS")
#endif
#ifdef SIGCHLD
		else SIGH(SIGCHLD, "CHLD")
#endif
#ifdef SIGCONT
		else SIGH(SIGCONT, "CONT")
#endif
#ifdef SIGFPE
		else SIGH(SIGFPE, "FPE")
#endif
#ifdef SIGHUP
		else SIGH(SIGHUP, "HUP")
#endif
#ifdef SIGINFO
		else SIGH(SIGINFO, "INFO")
#endif
#ifdef SIGILL
		else SIGH(SIGILL, "ILL")
#endif
#ifdef SIGINT
		else SIGH(SIGINT, "INT")
#endif
#ifdef SIGKILL
		else SIGH(SIGKILL, "KILL")
#endif
#ifdef SIGPIPE
		else SIGH(SIGPIPE, "PIPE")
#endif
#ifdef SIGPOLL
		else SIGH(SIGPOLL, "POLL")
#endif
#ifdef SIGRTMIN
		else SIGH(SIGRTMIN, "RTMIN")
#endif 
#ifdef SIGRTMAX
		else SIGH(SIGRTMAX, "RTMAX")
#endif
#ifdef SIGQUIT
		else SIGH(SIGQUIT, "QUIT")
#endif
#ifdef SIGSEGV
		else SIGH(SIGSEGV, "SEGV")
#endif
#ifdef SIGSTOP
		else SIGH(SIGSTOP, "STOP")
#endif
#ifdef SIGSYS
		else SIGH(SIGSYS, "SYS")
#endif
#ifdef SIGTERM
		else SIGH(SIGTERM, "TERM")
#endif
#ifdef SIGTSTP
		else SIGH(SIGTSTP, "TSTP")
#endif
#ifdef SIGTTIN
		else SIGH(SIGTTIN, "TTIN")
#endif
#ifdef SIGTTOU
		else SIGH(SIGTTOU, "TTOU")
#endif
#ifdef SIGTRAP
		else SIGH(SIGTRAP, "TRAP")
#endif
#ifdef SIGURG
		else SIGH(SIGURG, "URG")
#endif
#ifdef SIGUSR1
		else SIGH(SIGUSR1, "USR1")
#endif
#ifdef SIGUSR2
		else SIGH(SIGUSR2, "USR2")
#endif
#ifdef SIGXCPU
		else SIGH(SIGXCPU, "XCPU")
#endif
#ifdef SIGXFSZ
		else SIGH(SIGXFSZ, "XFSZ")
#endif
#ifdef SIGWINCH
		else SIGH(SIGWINCH, "WINCH")
#endif
		else if (is_signal_valid(i))
			malloc_sprintf(&signal_name[i], "SIG%d", i);
		else
			signal_name[i] = NULL;
	}
}

const char *	get_signal_name (int signo)
{
	static	char	static_signal_name[128];

	if (signo <= 0 || signo > MY_SIG_MAX || signal_name[signo] == NULL)
	{
		snprintf(static_signal_name, 127, "SIG%d", signo);
		return static_signal_name;
	}
	else
		return signal_name[signo];
}

int	get_signal_by_name (const char *signame)
{
	int	i;
	size_t	len;

	len = strlen(signame);

	for (i = 1; i < MY_SIG_MAX; i++)
	{
		if (!my_strnicmp(get_signal_name(i), signame, len))
			return i;
	}
	return -1;
}

/*
 * This is from https://github.com/rxi/uuid4/blob/<redacted>/src/uuid4.c
 */
/**
 * Copyright (c) 2018 rxi
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the MIT license. See LICENSE for details.
 */

static char *	uuid4_generate_internal (int dashes)
{
static const char *template_with_dashes = "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx";
static const char *template_without_dashes = "xxxxxxxxxxxx4xxxyxxxxxxxxxxxxxxx";
static const char *chars = "0123456789abcdef";
	unsigned char *	s;
	const char *	p;
	int 		i, n;
	char		*dst, *retval;

#define UUID4_BUFFER_SIZE	16
	s = alloca(UUID4_BUFFER_SIZE);
	RAND_bytes(s, UUID4_BUFFER_SIZE);

	dst = retval = new_malloc(64);
	memset(retval, 0, 64);

	/* build string */
	if (dashes)
		p = template_with_dashes;
	else
		p = template_without_dashes;

	for (i = 0; *p; p++, dst++)
	{
		n = s[i >> 1];
		n = (i & 1) ? (n >> 4) : (n & 0xf);

		switch (*p) 
		{
			case 'x': 
				*dst = chars[n];
				i++;  
				break;
			case 'y': 
				*dst = chars[(n & 0x3) + 8];  
				i++;  
				break;
			default: 
				*dst = *p;
		}
	}
	*dst = 0;
	return retval;
}

char *	uuid4_generate (void)
{
	return uuid4_generate_internal(1);
}

char *	uuid4_generate_no_dashes (void)
{
	return uuid4_generate_internal(0);
}

/* End of stuff from from https://github.com/rxi/uuid4/blob/<redacted>/src/uuid4.c */

/*
 * I sourced this from https://en.wikipedia.org/wiki/Code_page_437
 */
static  uint32_t       cp437map[256] = {
#if 0
/* 00-07 */     0x0000, 0x263a, 0x263b, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022,
/* 08-0F */     0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640, 0x266a, 0x266b, 0x263c,
/* 10-17 */     0x25ba, 0x25c4, 0x2195, 0x203c, 0x00b6, 0x0017, 0x25ac, 0x21a8,
/* 18-1F */     0x2191, 0x2193, 0x2192, 0x2190, 0x221f, 0x2194, 0x25b2, 0x25bc,
#else
/* 00-07 */     0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007,
/* 08-0F */     0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x000F,
/* 10-17 */     0x0010, 0x0011, 0x0012, 0x0013, 0x0014, 0x0015, 0x0016, 0x0017,
/* 18-1F */     0x0018, 0x0019, 0x001A, 0x001B, 0x001C, 0x001D, 0x001E, 0x001F,
#endif
/* 20-27 */     0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027,
/* 28-2F */     0x0028, 0x0029, 0x002a, 0x002b, 0x002c, 0x002d, 0x002e, 0x002f,
/* 30-37 */     0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
/* 38-3F */     0x0038, 0x0039, 0x003a, 0x003b, 0x003c, 0x003d, 0x003e, 0x003f,
/* 40-47 */     0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
/* 48-4F */     0x0048, 0x0049, 0x004a, 0x004b, 0x004c, 0x004d, 0x004e, 0x004f,
/* 50-57 */     0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
/* 58-5F */     0x0058, 0x0059, 0x005a, 0x005b, 0x005c, 0x005d, 0x005e, 0x005f,
/* 60-67 */     0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
/* 68-6F */     0x0068, 0x0069, 0x006a, 0x006b, 0x006c, 0x006d, 0x006e, 0x006f,
/* 70-77 */     0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
/* 78-7F */     0x0078, 0x0079, 0x007a, 0x007b, 0x007c, 0x007d, 0x007e, 0x2302,
/* 80-87 */     0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7,
/* 88-8F */     0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
/* 90-97 */     0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9,
/* 98-9F */     0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192,
/* A0-A7 */     0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba,
/* A8-AF */     0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
/* B0-B7 */     0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
/* B8-BF */     0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,
/* C0-C7 */     0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f,
/* C8-CF */     0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
/* D0-D7 */     0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b,
/* D8-DF */     0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
/* E0-E7 */     0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4,
/* E8-EF */     0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5, 0x2229,
/* F0-F7 */     0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248,
/* F8-FF */     0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0
};

/*
 * cp437_to_ucs - Convert a CP437 byte to a unicode code point.
 *
 * Arguments:
 *	cp437_byte - A single character, hopefully encoded in CP437.
 *
 * Return value:
 *	The unicode code point corresponding to that CP437 character.
 *
 * Note:
 *	This is a helper function for the function below, which 
 *	converts into UTF8, which is probably what you want.
 */
static uint32_t       cp437_to_ucs (unsigned char cp437_byte)
{
	return cp437map[cp437_byte];
}


/*
 * cp437_to_utf8 - Convert a CP437 string to UTF8 when the locale is missing
 *
 * Arguments:
 *	input	 - A CP437-encoded string
 *	inputlen - How many bytes are in 'input'
 *	destlen	 - A pointer where to store the number of output bytes
 *
 * Return value:
 *	A nul-terminated, malloced UTF8 string whose length is stored in *destlen
 *
 * Notes:
 *	Some systems don't have the CP437 locale (*cough*mac*cough*).  
 *	But we really need to support CP437 for ascii art scripts.  
 *	So this hack is the result
 */
char *  cp437_to_utf8 (const char *input, size_t inputlen, size_t *destlen)
{
	char *	dest;
	size_t		dest_len;
	size_t		s, d;
	char *		y;
	uint32_t	codepoint;
	char *		utf8str;

	/*
	 * We are going to convert 'src' to 'dest'.
	 * No code points results in more than 6 bytes.
	 * So 6 * numbytes plus one for nul is big enough
	 */
	dest_len = inputlen * 6 + 1;
	dest = new_malloc(dest_len);

	/*
	 * Now let's walk each byte in the (cp437-encoded) source.
	 * We convert the cp437 byte into a unicode code point.
	 * Then we convert the code point to utf8.
	 * Then we append that utf8 to the destination string.
	 */
	utf8str = alloca(16);
	for (s = d = 0; s < inputlen; s++)
	{
		codepoint = cp437_to_ucs((unsigned char)input[s]);
		ucs_to_utf8(codepoint, utf8str, 16);
		y = utf8str;
		while (*y)
		{
			if (d >= dest_len)
				break;
			dest[d++] = *y++;
		}
	}

	/* now nul-terminate the string, and return its length */
	if (d < dest_len)
	{
		dest[d] = 0;
		dest_len = d + 1;
	}
	else
		dest[dest_len - 1] = 0;

	*destlen = dest_len;
	return dest;
}

/***********************************************************************/
/* This probably belongs in functions.c, but it lives here for now */


static	int	rgb_256_to_6[256] = {
/* 00-07 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 08-15 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 16-23 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 24-31 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 32-39 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 40-47 */	0,	0,	0,	0,	0,	0,	0,	0,
/* 48-55 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 56-63 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 64-71 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 72-88 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 80-87 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 88-95 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 96-103 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 104-111 */	1,	1,	1,	1,	1,	1,	1,	1,
/* 112-119 */	1,	1,	2,	2,	2,	2,	2,	2,
/* 120-127 */	2,	2,	2,	2,	2,	2,	2,	2,

/* 128-135 */	2,	2,	2,	2,	2,	2,	2,	2,
/* 136-143 */	2,	2,	2,	2,	2,	2,	2,	2,
/* 144-151 */	2,	2,	2,	2,	2,	2,	2,	2,
/* 152-159 */	2,	2,	2,	3,	3,	3,	3,	3,
/* 160-167 */	3,	3,	3,	3,	3,	3,	3,	3,
/* 168-175 */	3,	3,	3,	3,	3,	3,	3,	3,
/* 176-183 */	3,	3,	3,	3,	3,	3,	3,	3,
/* 184-191 */	3,	3,	3,	3,	3,	3,	3,	3,
/* 192-199 */	3,	3,	3,	4,	4,	4,	4,	4,
/* 200-207 */	4,	4,	4,	4,	4,	4,	4,	4,
/* 208-215 */	4,	4,	4,	4,	4,	4,	4,	4,
/* 216-223 */	4,	4,	4,	4,	4,	4,	4,	4,
/* 224-231 */	4,	4,	4,	4,	4,	4,	4,	4,
/* 232-239 */	4,	4,	4,	5,	5,	5,	5,	5,
/* 240-247 */	5,	5,	5,	5,	5,	5,	5,	5,
/* 248-255 */	5,	5,	5,	5,	5,	5,	5,	5
};

static int	rgb_256_to_grayscale[256] = {
/* 00-07 */	16,	16,	16,	16,	16,	232,	232,	232,
/* 08-15 */	232,	232,	232,	232,	232,	232,	233,	233,
/* 16-23 */	233,	233,	233,	233,	233,	233,	233,	233,
/* 24-31 */	234,	234,	234,	234,	234,	234,	234,	234,
/* 32-39 */	234,	234,	235,	235,	235,	235,	235,	235,
/* 40-47 */	235,	235,	235,	235,	236,	236,	236,	236,
/* 48-55 */	236,	236,	236,	236,	236,	236,	237,	237,
/* 56-63 */	237,	237,	237,	237,	237,	237,	237,	237,
/* 64-71 */	238,	238,	238,	238,	238,	238,	238,	238,
/* 72-88 */	238,	238,	239,	239,	239,	239,	239,	239,
/* 80-87 */	239,	239,	239,	239,	240,	240,	240,	240,
/* 88-95 */	240,	240,	240,	240,	59,	59,	59,	59,
/* 96-103 */	59,	241,	241,	241,	241,	241,	241,	241,
/* 104-111 */	242,	242,	242,	242,	242,	242,	242,	242,
/* 112-119 */	242,	242,	243,	243,	243,	243,	243,	243,
/* 120-127 */	243,	243,	243,	243,	244,	244,	244,	244,

/* 128-135 */	244,	244,	244,	244,	102,	102,	102,	102,
/* 136-143 */	102,	245,	245,	245,	245,	245,	245,	245,
/* 144-151 */	246,	246,	246,	246,	246,	246,	246,	246,
/* 152-159 */	246,	246,	247,	247,	247,	247,	247,	247,
/* 160-167 */	247,	247,	247,	247,	248,	248,	248,	248,
/* 168-175 */	248,	248,	248,	248,	145,	145,	145,	145,
/* 176-183 */	145,	249,	249,	249,	249,	249,	249,	249,
/* 184-191 */	250,	250,	250,	250,	250,	250,	250,	250,
/* 192-199 */	250,	250,	251,	251,	251,	251,	251,	251,
/* 200-207 */	251,	251,	251,	251,	252,	252,	252,	252,
/* 208-215 */	252,	252,	252,	252,	188,	188,	188,	188,
/* 216-223 */	188,	253,	253,	253,	253,	253,	253,	253,
/* 224-231 */	254,	254,	254,	254,	254,	254,	254,	254,
/* 232-239 */	254,	254,	255,	255,	255,	255,	255,	255,
/* 240-247 */	255,	255,	255,	255,	255,	255,	255,	231,
/* 248-255 */	231,	231,	231,	231,	231,	231,	231,	231
};

int	rgb_to_256 (uint8_t r, uint8_t g, uint8_t b)
{
	int	reduced_r, reduced_g, reduced_b;

	reduced_r = rgb_256_to_6[r];
	reduced_g = rgb_256_to_6[g];
	reduced_b = rgb_256_to_6[b];

	/* Grayscale color */
	if (reduced_r == reduced_g && reduced_g == reduced_b)
	{
		int	reduced_gray;

		reduced_gray = ((int)r + g + b) / 3;
		if (reduced_gray > 255)
			reduced_gray = 255;
		else if (reduced_gray < 0)
			reduced_gray = 0;
		return rgb_256_to_grayscale[reduced_gray];
	}
	else
		return 16 + (reduced_r * 36 + reduced_g * 6 + reduced_b);
}

size_t	hex256 (uint8_t x, char **retval)
{
static const char hexnum[] = "0123456789ABCDEF";
	int	l = (x & 0xF0) >> 4;
	int	h = (x & 0x0F);

	**retval = hexnum[l];
	(*retval)++;
	**retval = hexnum[h];
	(*retval)++;
	**retval = 0;
	return 2;
}


const char *	nonull (const char *x)
{
	if (x != NULL)
		return x;
	else
		return empty_string;
}

const char *	coalesce (const char *one_, ...)
{
	va_list	args;

	va_start(args, one_);
	while (one_ == NULL)
		one_ = va_arg(args, const char *);
	va_end(args);
	return one_;
}

const char *	coalesce_empty (const char *one_, ...)
{
	va_list	args;

	va_start(args, one_);
	while (is_string_empty(one_))
		one_ = va_arg(args, const char *);
	va_end(args);
	return one_;
}

/*********************************************************************************/
/* 
 * Although I started with vibe coding here, I rewrote it all.
 * LLMs are nice for giving you the gist of your idea -- but there is peril
 * in asking llm's to write code for you when you do not necessarily have 
 * every constraint understood.  They will make assumptions and take liberties,
 * which you later realize you have to refactor.  Sometimes, LLM code just has 
 * a funny smell and you have to rewrite it.
 */

/*
 * get_kwarg_field - extract the next field from a kwarg string
 *
 * Arguments:
 *	inputptr	- A pointer to a kwarg string
 *	key		- (OUTPUT) A pointer to a string, for the key
 *			  IT WILL BE REPLACED.  PASS IN A PTR TO NULL.
 *			  YOU OWN IT.  YOU MUST NEW_FREE() IT.
 *	value		- (OUTPUT) A pointer to a string, for the key
 *			  IT WILL BE REPLACED.  PASS IN A PTR TO NULL.
 *			  YOU OWN IT.  YOU MUST NEW_FREE() IT.
 *
 * Return value;
 *	The number of bytes consumed in 'inputptr'
 *	Keep calling until the return value is 0.
 *
 * Notes:
 *	This imposes tha syntax (lexing) of kwarg string.  We do not 
 *	concern ourselves with what the data means.  See the function
 *	below, which imposes policy on converting to JSON.
 */
size_t	get_kwarg_field (const char *inputptr, char **key, char **value)
{
	const char *	str;
	int		p;
	size_t		inputlen;
	char *		extra;
	int		s;
	size_t		retval = 0;
	
	/*
	 * We scan the string.  A scan pauses for one or two (or three) things:
	 *  1. We find an equals sign
	 *  2. We find a colon (or an end-of-string)
	 *
	 * When we find #1, that is the end of the "key".
	 * When we find #2, that is the end of the "value".
	 *
	 * As a special case, if the first character we see in a key or a value
	 * is a '[' then we skip to the next unescaped ']' and copy everything 
	 * between it literally.  Remember to escape any ']'s inside the string!
	 *
	 * In every case, we unescape all escaped chars (\x -> x), whether
	 * inside []s or not.
	 *
	 * If there is no key, we don't change 'key'.  so pass in a ptr to NULL.
	 * If there is no value, we don't change 'value', so pass in a ptr to NULL.
	 * If there is a key or value, we malloc_strcpy() to the ptr you provide.
	 * Determining what NULLs should mean is the caller's job.
	 */

	if (!inputptr || !*inputptr)
		return 0;

	/* In the degenerate case of a purely empty field, skip it */
	if (*inputptr == ':')
		return 1;

	inputlen = strlen(inputptr) + 1;
	extra = new_malloc(inputlen);
	memset(extra, 0, inputlen);
	debug(DEBUG_KWARG_PARSE, "parsing %s, of length %d", inputptr, (int)inputlen);

	for (str = inputptr, s = 0, p = 0; str[p]; p++)
	{
		debug(DEBUG_KWARG_PARSE, "Looking at position %d, character %c", p, str[p]);

		/* Read one value */
		if (str[p] == '[')
		{
			p++;
			while (str[p])
			{
				if (str[p] == '\\')
				{
					/* Only honor \ if it's not the final char */
					if (str[p+1])
						p++;
					extra[s++] = str[p++];
				}
				else if (str[p] == ']')
					break;
				else
					extra[s++] = str[p++];
			}
		}
		else
		{
			while (str[p])
			{
				if (str[p] == '\\')
				{
					/* Only honor \ if it's not the final char */
					if (str[p+1])
						p++;
					extra[s++] = str[p++];
				}
				else if (str[p] == ':')
					goto got_value;
				else if (str[p] == '=')
				{
					/* Extract the key, but keep going! */
					extra[s++] = 0;
					malloc_strcpy(key, extra);
					debug(DEBUG_KWARG_PARSE, "Got key: %s", extra);

					/* Just to make sure not to leak the data */
					memset(extra, 0, s);
					s = 0;

					/* 
					 * XXX It may be superfluous to increment str
					 * and reset p here.
					 */
					str += p;
					retval += p;
					p = 0;
					break;
				}
				else
					extra[s++] = str[p++];
			}
		}
		if (!str[p])
			break;
	}
got_value:
	extra[s++] = 0;
	debug(DEBUG_KWARG_PARSE, "Got value: %s", extra);
	malloc_strcpy(value, extra);
	new_free(&extra);
	/* Don't walk over the nul! */
	if (str[p])
		p++;

	retval += p;
	return retval;
}


/*
 * kwarg_string_to_json - Convert a "kwarg string" to JSON
 *
 * Arguments:
 *	kwarg_string		- A "kwarg string" (see Notes)
 *	default_field_names	- An array of zero or more field names for 
 *				  leading positional arguments
 *				  This array must end in a NULL pointer.
 *				  If there are no leading positional arguments
 *				  this may be NULL.
 *
 * Return value:
 *	A cJSON Object instance containing the kwarg string
 *
 * Notes:
 *	The syntax of a kwarg string is described in the function above.
 *	This function imposes the policy of a kwarg string:
 *	  1. For each field in the string, get the (key, value) pair.
 *	  2. If there is no 'key', but there is a default field name
 *	     provided for that positional argument, use that.
 *	  3. If there is no 'value' then skip/ignore the field.
 *	  4. You may once, at any time, switch from not using keys to using keys.
 *	  5. Once you start using keys, you must keep using keys.  
 *           Fields without keys that should have them are skipped/ignored.
 *	  6. All parse errors are skipped/ignored, so that as much of the data
 *	     can be recovered as possible. 
 */
cJSON *	kwarg_string_to_json (const char *kwarg_string, const char **default_positional_keys)
{
	cJSON *	root;
	bool	named_fields_started = false;
	size_t	num_positional_keys;
	size_t	field_counter = 0; 
	char 	*key = NULL, 
		*value = NULL;
	size_t	bytes_consumed;

	if (!kwarg_string)
	{
		yell("Error: parse_kwarg_string received NULL input.");
		return NULL;
	}

	if (!(root = cJSON_CreateObject()))
	{
		yell("Error: Failed to create cJSON object.");
		return NULL;
	}

	/* Nothing in -> Nothing out */
	if (is_string_empty(kwarg_string))
		return root;

	/* How many leading positional fields can we honor? */
	num_positional_keys = 0;
	if (default_positional_keys)
	{
		while (default_positional_keys[num_positional_keys])
			num_positional_keys++;
	}

	named_fields_started = 0;
	field_counter = 0;
	while ((bytes_consumed = get_kwarg_field(kwarg_string, &key, &value)))
	{
/* Am I going to regret this? */
#if 0
		/* No value is an empty field -- skip/ignore it */
		if (is_string_empty(value))
		{
			debug(DEBUG_KWARG_PARSE, "Field %d is empty", (int)field_counter);
			goto advance;
		}
#endif

		if (is_string_empty(key))
		{
			if (named_fields_started || (field_counter >= num_positional_keys))
			{
				/* Positional arguments after named arguments -> ignore */
				yell("Warning: Unnamed field %ld ('%s') ignored", (long)field_counter, value);
				goto advance;
			}
			else
				malloc_strcpy(&key, default_positional_keys[field_counter]);
		}
		else
			named_fields_started = 1;

		debug(DEBUG_KWARG_PARSE, "Added %s = %s to json", key, value);
		if (!cJSON_AddStringToObject(root, key, value))
			yell("Warning: Field %ld ignored: it is not valid UTF-8", (long)field_counter);
advance:
		new_free(&key);
		new_free(&value);
		field_counter++;
		kwarg_string += bytes_consumed;
	}

	new_free(&key);
	new_free(&value);
	return root;
}

/*********************************************************************************/


/*********************************************************************************/
#ifndef HAVE_STRLCPY
/*	$OpenBSD: strlcpy.c,v 1.16 2019/01/25 00:19:25 millert Exp $	*/

/*
 * Copyright (c) 1998, 2015 Todd C. Miller <millert@openbsd.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * Copy string src to buffer dst of size dsize.  At most dsize-1
 * chars will be copied.  Always NUL terminates (unless dsize == 0).
 * Returns strlen(src); if retval >= dsize, truncation occurred.
 */
size_t	strlcpy (char *dst, const char *src, size_t dsize)
{
	const char *osrc = src;
	size_t nleft = dsize;

	/* Copy as many bytes as will fit. */
	if (nleft != 0) {
		while (--nleft != 0) {
			if ((*dst++ = *src++) == '\0')
				break;
		}
	}

	/* Not enough room in dst, add NUL and traverse rest of src. */
	if (nleft == 0) {
		if (dsize != 0)
			*dst = '\0';		/* NUL-terminate dst */
		while (*src++)
			;
	}

	return(src - osrc - 1);	/* count does not include NUL */
}
#endif

#ifndef HAVE_STRLCAT
/*	$OpenBSD: strlcat.c,v 1.19 2019/01/25 00:19:25 millert Exp $	*/

/*
 * Copyright (c) 1998, 2015 Todd C. Miller <millert@openbsd.org>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * Appends src to string dst of size dsize (unlike strncat, dsize is the
 * full size of dst, not space left).  At most dsize-1 characters
 * will be copied.  Always NUL terminates (unless dsize <= strlen(dst)).
 * Returns strlen(src) + MIN(dsize, strlen(initial dst)).
 * If retval >= dsize, truncation occurred.
 */
size_t	strlcat (char *dst, const char *src, size_t dsize)
{
	const char *odst = dst;
	const char *osrc = src;
	size_t n = dsize;
	size_t dlen;

	/* Find the end of dst and adjust bytes left but don't go past end. */
	while (n-- != 0 && *dst != '\0')
		dst++;
	dlen = dst - odst;
	n = dsize - dlen;

	if (n-- == 0)
		return(dlen + strlen(src));
	while (*src != '\0') {
		if (n != 0) {
			*dst++ = *src;
			n--;
		}
		src++;
	}
	*dst = '\0';

	return(dlen + (src - osrc));	/* count does not include NUL */
}
#endif


/* 
 * This insanity is brought to you by gemini and static analyzers 
 * who object to getpwuid().
 * -- public domain.
 */

struct passwd * my_getpwuid (uid_t uid) 
{
	static struct passwd 	pwd;
	static char 		buffer[4096]; 	/* This is a magic value.  Sue me */
	struct passwd *		result;
	int			err;

	/* getpwuid_r() uses "result = NULL" on failure. */
	err = getpwuid_r(uid, &pwd, buffer, sizeof(buffer), &result);

	if (err || !result)
		return NULL;

	return &pwd;
}

/*
 * This was suggested to me by gemini as a safe and well-defined way to check for 
 * an integer being within the range of a (time_t)
 */
bool	ld_to_intmax (long double number, intmax_t *result)
{
	long double	truncated;

	if (isnan(number) || isinf(number)) 
		return false;

	truncated = truncl(number);

	if (truncated > (long double) INTMAX_MAX || truncated < (long double) INTMAX_MIN) 
		return false;

	*result = (intmax_t) truncated;
	return true;
}


/*
 * This was suggested to me by gemini as a safe and well-defined way to check for 
 * an integer being within the range of a (time_t)
 */
int	is_valid_time_t (intmax_t seconds)
{
	time_t	converted;

	/* On systems where (time_t) is an (intmax_t) then all values are valid */
	if (sizeof(intmax_t) == sizeof(time_t))
		return 1;

	/*
	 * if "seconds" is out of range for (time_t),
	 * these two casts will cause violence to the
	 * value, which we can detect.
	 */
	converted = (time_t) seconds;
   	if ((intmax_t) converted != seconds)
		return 0;
	else
		return 1; 
}

long double	atolf (const char *x)
{
	/* This is just a hack for now */
	return strtold(x, NULL);
}

