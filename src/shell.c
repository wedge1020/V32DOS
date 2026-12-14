/* ****************************************************************************
 *  shell.c -- COMMAND.COM, the V32DOS command interpreter. Included by
 *  V32DOS.c after cmds.c, whose cmd_* functions it
 *  registers as the built-in commands.
 *
 *  What a line typed at the prompt does:
 *
 *   1. An INTERNAL command runs: CD, PATH, SET, EXIT and a bare device name.
 *      They change the shell's own state and have no file.
 *   2. Otherwise the word is looked up as a FILE: NAME.COM, then NAME.BAT,
 *      in the current directory and then every directory of PATH (and last
 *      of all C:\DOS, so that a PATH set to nothing cannot lose every
 *      command; the kernel inside V32BIOS has no modules of its own and
 *      looks in B:\DOS after that). A word with a path or a drive is looked for only there, and
 *      one with an extension is looked for only as written.
 *   3. A .BAT file runs line by line. A .COM file starts with a line
 *      "V32COM <kind> ...": BUILTIN <name> runs the built-in command <name>
 *      (the commands of C:\DOS are all stubs of this kind, cmdtab.c); DRIVER
 *      <file> runs the command of a driver module, loading its file first if
 *      need be (BYTEADDR.COM); SHELL marks COMMAND.COM itself. A .COM file
 *      that does not begin with that line but with the module magic is a
 *      PROGRAM: code, loaded and run by the loader (loader.c).
 *
 *  At boot the shell is itself a file. CONFIG.SYS may say SHELL=<file>;
 *  without it COMMAND.COM in the root of the boot device is used, and
 *  failing that C:\COMMAND.COM. The file is checked for its V32COM SHELL
 *  line before the shell starts (sh_load_shell). Should it be unusable the
 *  built-in commands are called directly, so a broken card never leaves
 *  the prompt without commands.
 * ****************************************************************************/

#define SH_MAX_BUILTINS 24
#define SH_BATCH_DEPTH  8

struct sh_builtin {
    char *name;
    void (*run)(char *tail);
};

static struct sh_builtin sh_builtins[SH_MAX_BUILTINS];
static int sh_builtin_count = 0;
static char dos_path[DOS_LINE_MAX];     /* PATH: directories, separated by ; */
static int sh_batch_depth = 0;
static int sh_have_shell = 0;           /* a COMMAND.COM was found at boot */
static char *sh_exts[2] = { ".COM", ".BAT" };

/* the loader (loader.c) */
static int mod_is_module(char *path);
static void mod_run_program(char *path, char *tail);
static int mod_load_driver(char *name);
static void bi_byteaddr(char *tail);

/* ---- the built-in commands ---------------------------------------------- */

/* the commands that take no argument, adapted to the common form */
static void bi_cls(char *tail) { (void)tail; cmd_cls(); }
static void bi_free(char *tail) { cmd_free(tail); }
static void bi_date(char *tail) { (void)tail; cmd_date(); }
static void bi_time(char *tail) { (void)tail; cmd_time(); }
static void bi_ver(char *tail) { (void)tail; cmd_ver(); }

static void sh_add(char *name, void (*run)(char *tail))
{
    if (sh_builtin_count >= SH_MAX_BUILTINS)
        return;
    sh_builtins[sh_builtin_count].name = name;
    sh_builtins[sh_builtin_count].run = run;
    sh_builtin_count++;
}

/* Boot: the commands built into the cartridge, and the default PATH. */
static void sh_register(void)
{
    sh_builtin_count = 0;
    sh_add("CLS", bi_cls);
    sh_add("DIR", cmd_dir);
    sh_add("MD", cmd_md);
    sh_add("RD", cmd_rd);
    sh_add("TYPE", cmd_type);
    sh_add("COPY", cmd_copy);
    sh_add("DEL", cmd_del);
    sh_add("REN", cmd_ren);
    sh_add("FREE", bi_free);
    sh_add("DATE", bi_date);
    sh_add("TIME", bi_time);
    sh_add("ECHO", cmd_echo);
    sh_add("VER", bi_ver);
    sh_add("BYTEADDR", bi_byteaddr);
    scopy(dos_path, "M:\\DOS;C:\\DOS");
    dos_shell_path[0] = '\0';
}

/* Run the built-in command of that name (or a driver's command). 1 if
 * there is one. */
static int sh_run_builtin(char *name, char *tail)
{
    int i;

    for (i = 0; i < sh_builtin_count; i++)
        if (streq(name, sh_builtins[i].name)) {
            sh_builtins[i].run(tail);
            return 1;
        }
    return dos_driver_command(name, tail);
}

static int sh_exists(char *name);

/* ---- the environment: SET ---------------------------------------------------- */

#define SH_ENV_MAX   64                 /* variables (16 until 20261213) */
#define SH_ENV_NAME  32                 /* name length + 1 (12 until 20261213) */
#define SH_LABEL     24

static char sh_env_name[SH_ENV_MAX][SH_ENV_NAME];
static char sh_env_val[SH_ENV_MAX][DOS_LINE_MAX];

static int sh_env_find(char *name)
{
    int i;

    for (i = 0; i < SH_ENV_MAX; i++)
        if (sh_env_name[i][0] != '\0' && streq(sh_env_name[i], name))
            return i;
    return -1;
}

/* the value of a variable, or 0 when it is not set */
static char *sh_env_get(char *name)
{
    int i = sh_env_find(name);

    return i < 0 ? 0 : sh_env_val[i];
}

/* NAME=value; an empty value removes the variable. 0 when the table is full. */
static int sh_env_set(char *name, char *val)
{
    int i = sh_env_find(name);
    int j;

    if (val[0] == '\0') {
        if (i >= 0)
            sh_env_name[i][0] = '\0';
        return 1;
    }
    if (i < 0) {
        for (j = 0; j < SH_ENV_MAX; j++)
            if (sh_env_name[j][0] == '\0') {
                i = j;
                break;
            }
        if (i < 0)
            return 0;
        for (j = 0; j < SH_ENV_NAME - 1 && name[j] != '\0'; j++)
            sh_env_name[i][j] = name[j];
        sh_env_name[i][j] = '\0';
    }
    for (j = 0; j < DOS_LINE_MAX - 1 && val[j] != '\0'; j++)
        sh_env_val[i][j] = val[j];
    sh_env_val[i][j] = '\0';
    return 1;
}

/* SET                 list the variables
 * SET NAME=value      set one (SET NAME= removes it)
 * SET /P NAME=prompt  show the prompt, read a line into NAME */
static void sh_cmd_set(char *tail)
{
    char name[SH_ENV_NAME];
    char val[DOS_LINE_MAX];
    int i = 0, j = 0, ask = 0;

    while (tail[i] == ' ')
        i++;
    if (tail[i] == '\0') {
        for (j = 0; j < SH_ENV_MAX; j++)
            if (sh_env_name[j][0] != '\0')
                printf("%s=%s\n", sh_env_name[j], sh_env_val[j]);
        return;
    }
    if (tail[i] == '/' && (tail[i + 1] == 'p' || tail[i + 1] == 'P')) {
        ask = 1;
        i += 2;
        while (tail[i] == ' ')
            i++;
    }
    while (tail[i] != '\0' && tail[i] != '=' && tail[i] != ' ') {
        if (j < SH_ENV_NAME - 1) {
            name[j] = upch(tail[i]);
            j++;
        }
        i++;
    }
    name[j] = '\0';
    while (tail[i] == ' ')
        i++;
    if (tail[i] != '=' || j == 0) {
        printf("Syntax: SET NAME=value  (SET /P NAME=prompt)\n");
        dos_errorlevel = 1;
        return;
    }
    i++;
    if (ask) {
        v32term_puts(tail + i);
        v32term_flush();
        dos_read_line(val, DOS_LINE_MAX);
    } else {
        scopy(val, tail + i);
    }
    if (!sh_env_set(name, val)) {
        printf("Environment is full\n");
        dos_errorlevel = 1;
    }
}

/* ---- batch files --------------------------------------------------------- */

static void execute_line(char *line);
static void sh_batch_exec(char *line);

static int sh_echo = 1;                 /* ECHO ON / ECHO OFF */
static char sh_params[SH_BATCH_DEPTH][DOS_LINE_MAX];   /* each running file's command tail */
static char sh_names[SH_BATCH_DEPTH][DOS_MAX_PATH + 16];   /* ...and its name (%0) */
static char sh_goto[SH_LABEL];  /* GOTO: the label wanted ("" none) */
static int sh_stop = 0;                 /* the running batch file ends (GOTO :EOF, ESC) */

/* the n-th blank-separated word of s (1 is the first; 0 the file's name) into out */
static void sh_param(int level, int n, char *out)
{
    char *s = sh_params[level < 0 ? 0 : level];
    int i = 0, j = 0, k;

    out[0] = '\0';
    if (level < 0)
        return;                     /* typed at the prompt: no parameters */
    if (n == 0) {
        scopy(out, sh_names[level]);
        return;
    }
    for (k = 1; k <= n; k++) {
        while (s[i] == ' ' || s[i] == '\t')
            i++;
        if (s[i] == '\0')
            return;
        if (k == n) {
            while (s[i] != '\0' && s[i] != ' ' && s[i] != '\t' && j < DOS_LINE_MAX - 1) {
                out[j] = s[i];
                i++;
                j++;
            }
            out[j] = '\0';
            return;
        }
        while (s[i] != '\0' && s[i] != ' ' && s[i] != '\t')
            i++;
    }
}

/* %1..%9, %0, %* (all parameters), %% and %NAME% (%ERRORLEVEL% too) in a line; level -1: typed at the prompt */
static void sh_expand(int level, char *src, char *dst)
{
    char tmp[DOS_LINE_MAX];
    char name[SH_ENV_NAME];
    int i = 0, o = 0, j, k, e, n;

    while (src[i] != '\0' && o < DOS_LINE_MAX - 1) {
        if (src[i] != '%') {
            dst[o] = src[i];
            o++;
            i++;
            continue;
        }
        if (src[i + 1] == '%') {
            dst[o] = '%';
            o++;
            i += 2;
            continue;
        }
        if (src[i + 1] == '*') {
            if (level >= 0)
                scopy(tmp, sh_params[level]);
            else
                tmp[0] = '\0';
            i += 2;
        } else if (src[i + 1] >= '0' && src[i + 1] <= '9') {
            sh_param(level, src[i + 1] - '0', tmp);
            i += 2;
        } else {
            j = i + 1;
            n = 0;
            while (src[j] != '\0' && src[j] != '%' && src[j] != ' ' && n < SH_ENV_NAME - 1) {
                name[n] = upch(src[j]);
                n++;
                j++;
            }
            name[n] = '\0';
            if (src[j] != '%' || n == 0) {      /* a lone %: keep it */
                dst[o] = '%';
                o++;
                i++;
                continue;
            }
            e = sh_env_find(name);
            if (e >= 0)
                scopy(tmp, sh_env_val[e]);
            else if (streq(name, "PATH"))
                scopy(tmp, dos_path);
            else if (streq(name, "ERRORLEVEL"))
                sprintf(tmp, "%d", dos_errorlevel);       /* the last command's exit status */
            else if (streq(name, "CD"))
                dos_show_cwd(tmp);                        /* the current directory, as the prompt shows it: MEM:\DIR */
            else
                tmp[0] = '\0';
            i = j + 1;
        }
        for (k = 0; tmp[k] != '\0' && o < DOS_LINE_MAX - 1; k++) {
            dst[o] = tmp[k];
            o++;
        }
    }
    dst[o] = '\0';
}

/* the next word of a line, as written (case kept), from *pos */
static void sh_rawword(char *line, int *pos, char *word, int max)
{
    int i = *pos, j = 0;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t') {
        if (j < max - 1) {
            word[j] = line[i];
            j++;
        }
        i++;
    }
    word[j] = '\0';
    *pos = i;
}

/* IF [/I] [NOT] EXIST file cmd | IF [/I] [NOT] ERRORLEVEL n cmd | IF [/I] [NOT] a==b cmd  (/I: the comparison ignores case;
 * /I and NOT may come in either order). Returns the command to run (an index into line), or -1 when the test fails. */
static int sh_if_test(char *line, int p)
{
    char w[DOS_LINE_MAX];
    char w2[DOS_LINE_MAX];
    char up[DOS_LINE_MAX];
    int negate = 0, nocase = 0, ok = 0, k, n;

    for (;;) {
        sh_rawword(line, &p, w, DOS_LINE_MAX);
        scopy(up, w);
        for (k = 0; up[k] != '\0'; k++)
            up[k] = upch(up[k]);
        if (streq(up, "NOT"))
            negate = 1;
        else if (streq(up, "/I"))
            nocase = 1;
        else
            break;
    }
    if (streq(up, "EXIST")) {
        sh_rawword(line, &p, w, DOS_LINE_MAX);
        ok = sh_exists(w);
    } else if (streq(up, "ERRORLEVEL")) {
        sh_rawword(line, &p, w, DOS_LINE_MAX);
        n = atoi(w);
        ok = dos_errorlevel >= n;
    } else {
        /* a==b, a == b, a== b, a =="b" */
        for (k = 0; w[k] != '\0' && !(w[k] == '=' && w[k + 1] == '='); k++)
            ;
        if (w[k] == '=') {
            scopy(w2, w + k + 2);
            w[k] = '\0';
            if (w2[0] == '\0')
                sh_rawword(line, &p, w2, DOS_LINE_MAX);
        } else {
            sh_rawword(line, &p, up, DOS_LINE_MAX);     /* the "==" */
            if (up[0] != '=' || up[1] != '=') {
                printf("Syntax error in IF\n");
                return -1;
            }
            if (up[2] != '\0')
                scopy(w2, up + 2);
            else
                sh_rawword(line, &p, w2, DOS_LINE_MAX);
        }
        if (nocase) {
            for (k = 0; w[k] != '\0'; k++)
                w[k] = upch(w[k]);
            for (k = 0; w2[k] != '\0'; k++)
                w2[k] = upch(w2[k]);
        }
        ok = streq(w, w2);
    }
    if (negate)
        ok = !ok;
    return ok ? p : -1;
}

/* GOTO label: remember it; run_batch does the jump once the line is done */
static void sh_set_goto(char *label)
{
    int i = 0, j = 0;

    while (label[i] == ' ' || label[i] == ':')
        i++;
    while (label[i] != '\0' && label[i] != ' ' && j < SH_LABEL - 1) {
        sh_goto[j] = upch(label[i]);
        j++;
        i++;
    }
    sh_goto[j] = '\0';
    if (j == 0) {
        printf("Label missing\n");
        sh_stop = 1;
    }
}

/* SHIFT: %2 becomes %1, and so on (%0 stays) */
static void sh_shift(int level)
{
    char *s;
    int i = 0, j = 0;

    if (level < 0)
        return;
    s = sh_params[level];
    while (s[i] == ' ' || s[i] == '\t')
        i++;
    while (s[i] != '\0' && s[i] != ' ' && s[i] != '\t')
        i++;
    while (s[i] == ' ' || s[i] == '\t')
        i++;
    while (s[i] != '\0') {
        s[j] = s[i];
        j++;
        i++;
    }
    s[j] = '\0';
}

/* ---- redirection and pipes ------------------------------------------------------- */

#define SH_PIPE_MAX 4                   /* pipes in one line */

static int sh_pipe_depth = 0;

/* Open `name` to write; with append the file's present contents are copied in first. NUL is a sink (-2).
 * -1 when it fails (the error is printed). */
static int sh_open_out(char *name, int append)
{
    int h, hr, c;
    char up[8];
    int i;

    for (i = 0; i < 7 && name[i] != '\0'; i++)
        up[i] = upch(name[i]);
    up[i] = '\0';
    if (streq(up, "NUL"))
        return -2;
    hr = -1;
    if (append && sh_exists(name))
        hr = dos_fopen(name, 0);
    h = dos_fopen(name, 1);
    if (h < 0) {
        if (hr >= 0)
            dos_fclose(hr);
        dos_print_error();
        return -1;
    }
    if (hr >= 0) {
        for (;;) {
            c = dos_fgetc(hr);
            if (c < 0)
                break;
            dos_fputc(h, c);
        }
        dos_fclose(hr);
    }
    return h;
}

/* the name of the temporary file stage n of a pipe writes: %TEMP%\PIPEn.TMP, else in the current directory */
static void sh_pipe_name(char *out, int n)
{
    int e = sh_env_find("TEMP");
    int len;

    out[0] = '\0';
    if (e >= 0) {
        scopy(out, sh_env_val[e]);
        len = slen(out);
        if (len > 0 && out[len - 1] != '\\' && out[len - 1] != ':')
            sappend(out, "\\");
    }
    sappend(out, "PIPE");
    len = slen(out);
    out[len] = '0' + n;
    out[len + 1] = '\0';
    sappend(out, ".TMP");
}

/* Run `fn` on the line with its redirections in place:  cmd < file   cmd > file   cmd >> file   a | b
 * Words in "quotes" are left alone. A pipe runs `a` with its output in a temporary file, then `b` reading
 * it (so the two never run at once); the temporary file is deleted afterwards. Where the redirected input
 * ends, a program reading it sees the end of the input (os->getline returns -1). */
static void sh_redirected(char *line, void (*fn)(char *))
{
    char work[DOS_LINE_MAX];
    char inf[DOS_MAX_PATH + 1];
    char outf[DOS_MAX_PATH + 1];
    char tmp[DOS_MAX_PATH + 16];
    int i = 0, o = 0, k, n, q = 0, append = 0, pipe = -1;
    int hi = -1, ho = -1, saved_out, saved_in, saved_eof;

    inf[0] = '\0';
    outf[0] = '\0';
    while (line[i] != '\0' && o < DOS_LINE_MAX - 1) {
        if (line[i] == '"')
            q = !q;
        if (!q && (line[i] == '<' || line[i] == '>')) {
            k = line[i];
            i++;
            if (k == '>' && line[i] == '>') {
                append = 1;
                i++;
            } else if (k == '>') {
                append = 0;
            }
            while (line[i] == ' ' || line[i] == '\t')
                i++;
            n = 0;
            while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && line[i] != '<' &&
                   line[i] != '>' && line[i] != '|') {
                if (n < DOS_MAX_PATH) {
                    if (k == '<')
                        inf[n] = line[i];
                    else
                        outf[n] = line[i];
                    n++;
                }
                i++;
            }
            if (k == '<')
                inf[n] = '\0';
            else
                outf[n] = '\0';
            if (n == 0) {
                printf("File name missing after %c\n", k);
                dos_errorlevel = 1;
                return;
            }
            continue;
        }
        if (!q && line[i] == '|') {
            pipe = i + 1;
            break;
        }
        work[o] = line[i];
        o++;
        i++;
    }
    while (o > 0 && (work[o - 1] == ' ' || work[o - 1] == '\t'))
        o--;                            /* "type x > y": no blank left behind x */
    work[o] = '\0';
    if (pipe < 0 && inf[0] == '\0' && outf[0] == '\0') {
        fn(work);
        return;
    }
    saved_out = dos_out_h;
    saved_in = dos_in_h;
    saved_eof = dos_in_eof;
    if (pipe >= 0) {
        if (sh_pipe_depth >= SH_PIPE_MAX) {
            printf("Too many pipes\n");
            dos_errorlevel = 1;
            return;
        }
        sh_pipe_name(tmp, sh_pipe_depth);
        ho = dos_fopen(tmp, 1);
        if (ho < 0) {
            dos_print_error();
            return;
        }
    } else if (outf[0] != '\0') {
        ho = sh_open_out(outf, append);
        if (ho == -1)
            return;
    }
    if (inf[0] != '\0') {
        hi = dos_fopen(inf, 0);
        if (hi < 0) {
            dos_print_error();
            if (ho >= 0)
                dos_fclose(ho);
            return;
        }
        dos_in_h = hi;
        dos_in_eof = 0;
    }
    if (ho != -1)
        dos_out_h = ho;
    fn(work);
    dos_out_h = saved_out;
    dos_in_h = saved_in;
    dos_in_eof = saved_eof;
    if (hi >= 0)
        dos_fclose(hi);
    if (ho >= 0 && dos_fclose(ho) < 0)
        dos_print_error();
    if (pipe >= 0) {                    /* the second half reads what the first wrote */
        hi = dos_fopen(tmp, 0);
        if (hi < 0) {
            dos_print_error();
            return;
        }
        dos_in_h = hi;
        dos_in_eof = 0;
        sh_pipe_depth++;
        sh_redirected(line + pipe, fn);
        sh_pipe_depth--;
        dos_in_h = saved_in;
        dos_in_eof = saved_eof;
        dos_fclose(hi);
        dos_delete(tmp);
    }
}

/* ---- FOR -------------------------------------------------------------------- */

#define SH_FOR_MAX   32                 /* names one wildcard gives */
#define SH_FOR_NAME  (DOS_MAX_PATH + 1)

/* the files that match a wildcarded item, with the directory part as written, into names (SH_FOR_NAME
 * characters each). How many. */
static int sh_for_wild(char *item, char *names, int max)
{
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    char dirpath[DOS_MAX_PATH];
    char dname[DOS_MAX_PATH];
    int device, i, n = 0;

    dos_split_wild(item, dirarg, comp);
    if (!dos_parse_path(dirpath, &device, dirarg) || dfs_state[device] != DOS_ST_READY)
        return 0;
    for (i = 0; i < DFS_ENTRIES && n < max; i++) {
        if (dfs_dir[device][i].path[0] == '\0' || dfs_dir[device][i].size < 0)
            continue;
        if (!path_list_child(dfs_dir[device][i].path, dirpath, dname) || !wild_match(comp, dname))
            continue;
        if (slen(dirarg) + slen(dname) >= SH_FOR_NAME)
            continue;
        scopy(names + n * SH_FOR_NAME, dirarg);
        sappend(names + n * SH_FOR_NAME, dname);
        n++;
    }
    return n;
}

/* FOR /L %v IN (start,step,end) DO command: the numbers start, start+step, ... up to end (down to it when step is negative),
 * `command` with %v replaced by each one. A step of 0 is an error; at most SH_FOR_LMAX numbers. */
#define SH_FOR_LMAX 100000

/* the number at t[*i] (blanks, commas and semicolons before it are skipped), or 0 with *ok cleared */
static int sh_for_int(char *t, int *i, int end, int *ok)
{
    int neg = 0, v = 0, digits = 0;

    while (*i < end && (t[*i] == ' ' || t[*i] == '\t' || t[*i] == ',' || t[*i] == ';'))
        (*i)++;
    if (*i < end && (t[*i] == '-' || t[*i] == '+')) {
        neg = t[*i] == '-';
        (*i)++;
    }
    while (*i < end && t[*i] >= '0' && t[*i] <= '9') {
        v = v * 10 + (t[*i] - '0');
        (*i)++;
        digits++;
    }
    if (!digits)
        *ok = 0;
    return neg ? -v : v;
}

/* FOR %v IN (item item ...) DO command   -- in a batch file write %%v. An item with * or ? is the
 * files that match it (in directory order). `body` runs the command once for each item with %v
 * replaced. A GOTO or a stop in the command ends the loop. */
static void sh_for(char *t, void (*body)(char *))
{
    char cmd[DOS_LINE_MAX];
    char item[SH_FOR_NAME];
    char up[8];
    char *names;
    char v;
    int i = 0, a, b, e, j, k, n, m, wild, ni, lmode = 0;

    while (t[i] == ' ' || t[i] == '\t')
        i++;
    if (t[i] == '/' && upch(t[i + 1]) == 'L' && (t[i + 2] == ' ' || t[i + 2] == '\t')) {
        lmode = 1;
        i += 2;
        while (t[i] == ' ' || t[i] == '\t')
            i++;
    }
    if (t[i] == '%' && t[i + 1] == '%')
        i++;
    if (t[i] != '%' || t[i + 1] == '\0' || t[i + 1] == ' ') {
        printf("Syntax: FOR %%v IN (set) DO command\n");
        dos_errorlevel = 1;
        return;
    }
    v = t[i + 1];
    i += 2;
    for (k = 0; k < 2; k++) {           /* the word IN, then the "(" */
        while (t[i] == ' ' || t[i] == '\t')
            i++;
        if (k == 0) {
            up[0] = upch(t[i]);
            up[1] = upch(t[i + 1]);
            up[2] = '\0';
            if (!streq(up, "IN") || (t[i + 2] != ' ' && t[i + 2] != '(' && t[i + 2] != '\t')) {
                printf("Syntax: FOR %%v IN (set) DO command\n");
                dos_errorlevel = 1;
                return;
            }
            i += 2;
        }
    }
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    if (t[i] != '(') {
        printf("Syntax: FOR %%v IN (set) DO command\n");
        dos_errorlevel = 1;
        return;
    }
    a = i + 1;
    e = a;                              /* the ")" ends the set */
    while (t[e] != '\0' && t[e] != ')')
        e++;
    if (t[e] != ')') {
        printf("Missing ) in FOR\n");
        dos_errorlevel = 1;
        return;
    }
    i = e + 1;
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    if (upch(t[i]) != 'D' || upch(t[i + 1]) != 'O' || (t[i + 2] != ' ' && t[i + 2] != '\t')) {
        printf("Syntax: FOR %%v IN (set) DO command\n");
        dos_errorlevel = 1;
        return;
    }
    i += 3;
    while (t[i] == ' ' || t[i] == '\t')
        i++;
    if (t[i] == '\0') {
        printf("Command missing after DO\n");
        dos_errorlevel = 1;
        return;
    }
    if (lmode) {                        /* FOR /L: start, step and end are numbers; no names */
        int from, step, to, ok = 1, x, count = 0;

        j = a;
        from = sh_for_int(t, &j, e, &ok);
        step = sh_for_int(t, &j, e, &ok);
        to = sh_for_int(t, &j, e, &ok);
        if (!ok || step == 0) {
            printf(ok ? "FOR /L: the step is 0\n" : "Syntax: FOR /L %%v IN (start,step,end) DO command\n");
            dos_errorlevel = 1;
            return;
        }
        for (x = from; (step > 0 ? x <= to : x >= to) && count < SH_FOR_LMAX && !sh_stop && sh_goto[0] == '\0'; x += step, count++) {
            sprintf(item, "%d", x);
            k = 0;
            for (n = i; t[n] != '\0' && k < DOS_LINE_MAX - 1; n++) {
                if (t[n] == '%' && t[n + 1] == v) {
                    for (b = 0; item[b] != '\0' && k < DOS_LINE_MAX - 1; b++)
                        cmd[k++] = item[b];
                    n++;
                } else {
                    cmd[k++] = t[n];
                }
            }
            cmd[k] = '\0';
            body(cmd);
            if (dos_break)
                break;
        }
        return;
    }
    names = (char *)malloc(SH_FOR_MAX * SH_FOR_NAME);
    if (names == NULL) {
        printf("Out of memory\n");
        dos_errorlevel = 1;
        return;
    }
    /* the items, one at a time: words separated by blanks, commas or semicolons */
    j = a;
    while (j < e && !sh_stop && sh_goto[0] == '\0') {
        while (j < e && (t[j] == ' ' || t[j] == '\t' || t[j] == ',' || t[j] == ';'))
            j++;
        if (j >= e)
            break;
        n = 0;
        wild = 0;
        while (j < e && t[j] != ' ' && t[j] != '\t' && t[j] != ',' && t[j] != ';') {
            if (n < SH_FOR_NAME - 1) {
                item[n] = t[j];
                n++;
            }
            if (t[j] == '*' || t[j] == '?')
                wild = 1;
            j++;
        }
        item[n] = '\0';
        if (wild) {
            m = sh_for_wild(item, names, SH_FOR_MAX);
        } else {
            scopy(names, item);
            m = 1;
        }
        for (ni = 0; ni < m && !sh_stop && sh_goto[0] == '\0'; ni++) {
            /* the command with %v replaced by the item */
            k = 0;
            for (n = i; t[n] != '\0' && k < DOS_LINE_MAX - 1; n++) {
                if (t[n] == '%' && t[n + 1] == v) {
                    for (b = 0; names[ni * SH_FOR_NAME + b] != '\0' && k < DOS_LINE_MAX - 1; b++) {
                        cmd[k] = names[ni * SH_FOR_NAME + b];
                        k++;
                    }
                    n++;
                } else {
                    cmd[k] = t[n];
                    k++;
                }
            }
            cmd[k] = '\0';
            body(cmd);
        }
    }
    free(names);
}

/* ---- the lines of a batch file -------------------------------------------------- */

static void run_batch(char *path, char *tail, char *label);

/* A command of a batch file or of the prompt after the redirections are taken off: the batch-only commands
 * (ECHO ON/OFF, ECHO., PAUSE, CALL, SHIFT), else a command as typed. */
static void sh_batch_simple(char *line)
{
    char cmd[32];
    int i = 0, j = 0, p;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && j < 31) {
        cmd[j] = upch(line[i]);
        j++;
        i++;
    }
    cmd[j] = '\0';
    p = i;
    while (line[p] == ' ' || line[p] == '\t')
        p++;
    if (streq(cmd, "ECHO")) {
        if (upch(line[p]) == 'O' && upch(line[p + 1]) == 'N' && line[p + 2] == '\0') {
            sh_echo = 1;
            return;
        }
        if (upch(line[p]) == 'O' && upch(line[p + 1]) == 'F' && upch(line[p + 2]) == 'F' &&
            line[p + 3] == '\0') {
            sh_echo = 0;
            return;
        }
    }
    if (streq(cmd, "ECHO.")) {          /* ECHO. is a blank line (or the text after it) */
        printf("%s\n", line + p);
        return;
    }
    if (streq(cmd, "PAUSE")) {
        printf("Press any key to continue . . .");
        v32term_flush();
        dos_raw_key();
        printf("\n");
        return;
    }
    if (streq(cmd, "SHIFT")) {
        sh_shift(sh_batch_depth - 1);
        return;
    }
    if (streq(cmd, "CALL")) {
        if (line[p] == ':') {           /* CALL :label args -- a subroutine of this file */
            char lab[SH_LABEL];

            if (sh_batch_depth == 0) {
                printf("CALL :label works in a batch file\n");
                dos_errorlevel = 1;
                return;
            }
            j = 0;
            p++;
            while (line[p] != '\0' && line[p] != ' ' && line[p] != '\t' && j < SH_LABEL - 1) {
                lab[j] = upch(line[p]);
                j++;
                p++;
            }
            lab[j] = '\0';
            while (line[p] == ' ' || line[p] == '\t')
                p++;
            run_batch(sh_names[sh_batch_depth - 1], line + p, lab);
            return;
        }
        sh_batch_exec(line + p);        /* another batch file: it already returns to its caller */
        return;
    }
    execute_line(line);
}

/* One line of a batch file, already expanded. IF and FOR run the command inside them the same way; the
 * rest has its redirections taken off first. */
static void sh_batch_exec(char *line)
{
    char cmd[32];
    int i = 0, j = 0, p;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && j < 31) {
        cmd[j] = upch(line[i]);
        j++;
        i++;
    }
    cmd[j] = '\0';
    p = i;
    while (line[p] == ' ' || line[p] == '\t')
        p++;
    if (cmd[0] == '\0' || streq(cmd, "REM"))
        return;
    if (streq(cmd, "GOTO")) {
        sh_set_goto(line + p);
        return;
    }
    if (streq(cmd, "IF")) {
        p = sh_if_test(line, p);
        if (p >= 0)
            sh_batch_exec(line + p);
        return;
    }
    if (streq(cmd, "FOR")) {
        sh_for(line + p, sh_batch_exec);
        return;
    }
    sh_redirected(line, sh_batch_simple);
}

/* Read the next line of the batch file into line. 0 at the end of the file. */
static int sh_batch_line(int h, char *line)
{
    int c, i = 0;

    for (;;) {
        c = dos_fgetc(h);
        if (c < 0) {
            line[i] = '\0';
            return i > 0;
        }
        c &= 255;
        if (c == 13)
            continue;
        if (c == 10) {
            line[i] = '\0';
            return 1;
        }
        if (i < DOS_LINE_MAX - 1) {
            line[i] = c;
            i++;
        }
    }
}

/* is `line` the label :name (the word after the colon, up to a blank) */
static int sh_is_label(char *line, char *name)
{
    char w[SH_LABEL];
    int i = 0, j = 0;

    while (line[i] == ' ')
        i++;
    if (line[i] != ':')
        return 0;
    i++;
    while (line[i] == ':' || line[i] == ' ')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && j < SH_LABEL - 1) {
        w[j] = upch(line[i]);
        j++;
        i++;
    }
    w[j] = '\0';
    return streq(w, name);
}

/* Open the file again and read up to the line after the label. The handle (positioned there), or -1
 * with the file closed when there is no such label. */
static int sh_seek_label(int h, char *path, char *label, char *raw)
{
    if (h >= 0)
        dos_fclose(h);
    h = dos_fopen(path, 0);
    while (h >= 0 && sh_batch_line(h, raw))
        if (sh_is_label(raw, label))
            return h;
    if (h >= 0)
        dos_fclose(h);
    return -1;
}

/* Run a .BAT file. Each line is expanded (%1 %VAR% %*), echoed unless ECHO is off or the line
 * starts with @, and executed as if typed; REM, :labels, GOTO, IF, FOR, SHIFT, PAUSE and CALL are the
 * batch file's own. `tail` is what followed the file's name. With a label the file is run from that
 * label on (CALL :label), up to a GOTO :EOF or the end of the file. */
static void run_batch(char *path, char *tail, char *label)
{
    char raw[DOS_LINE_MAX];
    char line[DOS_LINE_MAX];
    char file[DOS_MAX_PATH + 16];
    int h, level, quiet, i;

    if (sh_batch_depth >= SH_BATCH_DEPTH) {
        printf("Batch files nested too deeply\n");
        dos_errorlevel = 1;
        return;
    }
    scopy(file, path);                  /* path may be sh_names of the level that is about to be reused */
    if (label[0] != '\0') {
        h = sh_seek_label(-1, file, label, raw);
        if (h < 0) {
            printf("Label not found: %s\n", label);
            dos_errorlevel = 1;
            return;
        }
    } else {
        h = dos_fopen(file, 0);
        if (h < 0) {
            dos_print_error();
            return;
        }
    }
    level = sh_batch_depth;
    scopy(sh_names[level], file);
    for (i = 0; i < DOS_LINE_MAX - 1 && tail[i] != '\0'; i++)
        sh_params[level][i] = tail[i];
    sh_params[level][i] = '\0';
    sh_batch_depth++;
    sh_stop = 0;
    while (!sh_stop && sh_batch_line(h, raw)) {
        i = 0;
        while (raw[i] == ' ' || raw[i] == '\t')
            i++;
        quiet = 0;
        if (raw[i] == '@') {
            quiet = 1;
            i++;
        }
        if (raw[i] == ':')
            continue;                   /* a label */
        sh_expand(level, raw + i, line);
        if (sh_echo && !quiet && line[0] != '\0') {
            v32term_puts(line);
            v32term_putc('\n');
            v32term_flush();
        }
        sh_goto[0] = '\0';
        sh_batch_exec(line);
        if (sh_goto[0] == '\0')
            continue;
        if (streq(sh_goto, "EOF"))
            break;
        /* the jump: start the file again and look for the label (ESC stops a loop) */
        if (dos_poll_key() == 27) {
            printf("Batch file stopped\n");
            break;
        }
        h = sh_seek_label(h, file, sh_goto, raw);
        if (h < 0) {
            printf("Label not found: %s\n", sh_goto);
            dos_errorlevel = 1;
            break;
        }
    }
    sh_stop = 0;
    sh_goto[0] = '\0';
    sh_batch_depth--;
    if (sh_batch_depth == 0)
        sh_echo = 1;
    if (h >= 0)
        dos_fclose(h);
}

/* ---- finding a command file ----------------------------------------------- */

/* is there a file of that name (not a directory) on a mounted device? Quiet:
 * no error is printed, and the file is not opened. */
static int sh_exists(char *name)
{
    char p[DOS_MAX_PATH];
    int device, idx;

    if (!dos_parse_path(p, &device, name))
        return 0;
    if (dfs_state[device] != DOS_ST_READY)
        return 0;
    idx = dfs_find(device, p);
    return idx >= 0 && dfs_dir[device][idx].size >= 0;
}

/* dir (dlen characters of it) + a backslash if it needs one + name + ext
 * into out. 0 when that would be too long for a path. */
static int sh_join(char *out, char *dir, int dlen, char *name, char *ext)
{
    int n, i;

    if (dlen + slen(name) + slen(ext) + 2 > DOS_MAX_PATH + 8)
        return 0;
    for (i = 0; i < dlen; i++)
        out[i] = dir[i];
    n = dlen;
    if (n > 0 && out[n - 1] != '\\' && out[n - 1] != ':') {
        out[n] = '\\';
        n++;
    }
    out[n] = '\0';
    sappend(out, name);
    sappend(out, ext);
    return 1;
}

/* try name + each extension in one directory. 1 and `found` if one exists */
static int sh_try_dir(char *found, char *dir, int dlen, char *name, int hasdot)
{
    int e;

    for (e = 0; e < 2; e++) {
        if (hasdot) {
            if (e > 0)
                return 0;
            if (!sh_join(found, dir, dlen, name, ""))
                return 0;
        } else if (!sh_join(found, dir, dlen, name, sh_exts[e]))
            continue;
        if (sh_exists(found))
            return 1;
    }
    return 0;
}

/* Where is the command file `cmd`? `found` (DOS_MAX_PATH + 16) gets its path. */
static int sh_find(char *cmd, char *found)
{
    int i, sep = -1, hasdot = 0, qualified = 0, n, a, b;

    for (i = 0; cmd[i] != '\0'; i++)
        if (cmd[i] == '\\' || cmd[i] == '/' || cmd[i] == ':') {
            qualified = 1;
            sep = i;
        }
    for (i = sep + 1; cmd[i] != '\0'; i++)
        if (cmd[i] == '.')
            hasdot = 1;
    n = slen(cmd);
    if (hasdot && !(n > 4 && (streq(cmd + n - 4, ".COM") ||
                              streq(cmd + n - 4, ".BAT"))))
        return 0;                       /* an extension that is not runnable */
    if (sh_try_dir(found, "", 0, cmd, hasdot))
        return 1;                       /* the current directory */
    if (qualified)
        return 0;
    a = 0;
    while (dos_path[a] != '\0') {        /* PATH, entry by entry */
        b = a;
        while (dos_path[b] != '\0' && dos_path[b] != ';')
            b++;
        if (b > a && sh_try_dir(found, dos_path + a, b - a, cmd, hasdot))
            return 1;
        a = b;
        if (dos_path[a] == ';')
            a++;
    }
    if (sh_try_dir(found, "C:\\DOS", 6, cmd, hasdot))
        return 1;
    /* the kernel inside V32BIOS has no commands of its own: the ROM disk has them all */
    return dos_in_bios() && dfs_state[DOS_DEV_BIOS] == DOS_ST_READY &&
           sh_try_dir(found, "B:\\DOS", 6, cmd, hasdot);
}

/* ---- running a command file ------------------------------------------------ */

/* the first line of a file, up to max - 1 characters. 0 if it won't open */
static int sh_read_line(char *path, char *line, int max)
{
    int h, c, i = 0;

    h = dos_fopen(path, 0);
    if (h < 0)
        return 0;
    for (;;) {
        c = dos_fgetc(h);
        if (c < 0)
            break;
        c &= 255;
        if (c == '\n' || c == '\r')
            break;
        if (i < max - 1) {
            line[i] = c;
            i++;
        }
    }
    line[i] = '\0';
    dos_fclose(h);
    return 1;
}

/* the next blank-separated word of line, from *pos, into word */
static void sh_word(char *line, int *pos, char *word, int max)
{
    int i = *pos, j = 0;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t') {
        if (j < max - 1) {
            word[j] = upch(line[i]);
            j++;
        }
        i++;
    }
    word[j] = '\0';
    *pos = i;
}

/* A command that belongs to a driver file: run `tail` as the driver's
 * command, loading the driver's file first if it is not in memory yet. */
static void sh_run_driver(char *name, char *tail)
{
    struct dos_driver *d = dos_driver_find(name);

    if (d == 0 || !d->present) {
        if (!mod_load_driver(name))
            return;
        d = dos_driver_find(name);
    }
    if (d == 0 || d->run == 0) {
        printf("%s has no command\n", name);
        return;
    }
    d->run(tail);
}

static void bi_byteaddr(char *tail)
{
    sh_run_driver("BYTEADDR.SYS", tail);
}

/* Run a command file found by sh_find. */
static void sh_exec_file(char *path, char *tail)
{
    char line[DOS_LINE_MAX];
    char magic[16];
    char kind[16];
    char name[32];
    int p = 0, n;

    n = slen(path);
    if (n > 4 && streq(path + n - 4, ".BAT")) {
        run_batch(path, tail, "");
        return;
    }
    if (mod_is_module(path)) {          /* a program: code, not a stub */
        mod_run_program(path, tail);
        return;
    }
    if (!sh_read_line(path, line, DOS_LINE_MAX)) {
        dos_print_error();
        return;
    }
    sh_word(line, &p, magic, 16);
    if (!streq(magic, "V32COM")) {
        printf("%s is not a V32DOS program\n", path);
        return;
    }
    sh_word(line, &p, kind, 16);
    if (streq(kind, "BUILTIN")) {
        sh_word(line, &p, name, 32);
        if (!sh_run_builtin(name, tail))
            printf("%s: the built-in command %s is missing\n", path, name);
    } else if (streq(kind, "DRIVER")) {
        sh_word(line, &p, name, 32);
        sh_run_driver(name, tail);
    } else if (streq(kind, "SHELL")) {
        printf("COMMAND.COM is already running\n");
    } else {
        printf("%s: program type %s is not supported\n", path, kind);
    }
}

/* PROMPT text sets the PROMPT variable (the prompt's look, V32DOS.c dos_print_prompt); PROMPT alone goes back to $P$G. As in
 * MS-DOS it is only a variable: SET PROMPT=... and %PROMPT% work too. */
static void sh_cmd_prompt(char *tail)
{
    while (*tail == ' ' || *tail == '\t' || *tail == '=')
        tail++;
    if (!sh_env_set("PROMPT", tail)) {
        printf("Environment is full\n");
        dos_errorlevel = 1;
    }
}

/* ---- completing a name at the prompt (Tab, V32DOS.c dos_getline) ------------- */

#define SH_COMP_MAX  64                 /* candidates one Tab collects */

static char sh_comp[SH_COMP_MAX][SH_FOR_NAME];
static int sh_comp_n;

static void sh_comp_add(char *name)
{
    int i;

    for (i = 0; i < sh_comp_n; i++)
        if (streq(sh_comp[i], name))
            return;
    if (sh_comp_n < SH_COMP_MAX && slen(name) < SH_FOR_NAME) {
        scopy(sh_comp[sh_comp_n], name);
        sh_comp_n++;
    }
}

/* the names in directory dirarg (as typed, "" the current one) that start with comp, into sh_comp.
 * mode 0: files and directories, with dirarg in front (a directory gets a trailing \);
 * mode 1: commands: .COM and .BAT files, by their name alone (no directory, no extension);
 * mode 2: directories only, with dirarg in front and a trailing \. */
static void sh_comp_dir(char *dirarg, char *comp, int mode)
{
    char dirpath[DOS_MAX_PATH];
    char dname[DOS_MAX_PATH];
    char full[SH_FOR_NAME + 2];
    int device, i, n, dir, k = slen(comp);

    if (!dos_parse_path(dirpath, &device, dirarg) || dfs_state[device] != DOS_ST_READY)
        return;
    for (i = 0; i < DFS_ENTRIES; i++) {
        if (dfs_dir[device][i].path[0] == '\0')
            continue;
        if (!path_list_child(dfs_dir[device][i].path, dirpath, dname))
            continue;
        if (slen(dname) < k || memcmp(dname, comp, k * sizeof(char)) != 0)
            continue;
        n = slen(dname);
        dir = dfs_dir[device][i].size < 0;
        if (mode == 1) {
            if (dir || n < 5 || !(streq(dname + n - 4, ".COM") || streq(dname + n - 4, ".BAT")))
                continue;
            dname[n - 4] = '\0';
            sh_comp_add(dname);
            continue;
        }
        if (mode == 2 && !dir)
            continue;
        if (slen(dirarg) + n + 1 >= SH_FOR_NAME)
            continue;
        scopy(full, dirarg);
        sappend(full, dname);
        if (dir)
            sappend(full, "\\");
        sh_comp_add(full);
    }
}

/* Collect the completions of `word` (upper-cased) into sh_comp; how many. first: it is the command word, so it completes
 * to an internal command, a command on the PATH, in C:\DOS (B:\DOS in the BIOS), a .COM or .BAT here (all by name alone)
 * or a directory here; otherwise, and for a word with a path in it, to any file or directory. */
static int sh_complete(char *word, int first)
{
    static char *internal[] = { "CD", "CHDIR", "PATH", "SET", "PROMPT", "EXIT", "FOR", 0 };   /* the batch-only ones are left out */
    char dirarg[DOS_LINE_MAX];
    char comp[DOS_LINE_MAX];
    int i, a, b, sep = -1, k;

    sh_comp_n = 0;
    for (i = 0; word[i] != '\0'; i++)
        if (word[i] == '\\' || word[i] == '/' || word[i] == ':')
            sep = i;
    for (i = 0; i <= sep; i++)
        dirarg[i] = word[i];
    dirarg[i] = '\0';
    scopy(comp, word + sep + 1);
    if (!first || sep >= 0) {
        sh_comp_dir(dirarg, comp, 0);
        return sh_comp_n;
    }
    k = slen(comp);
    for (i = 0; internal[i] != 0; i++)
        if (slen(internal[i]) >= k && memcmp(internal[i], comp, k * sizeof(char)) == 0)
            sh_comp_add(internal[i]);
    a = 0;
    while (dos_path[a] != '\0') {
        b = a;
        while (dos_path[b] != '\0' && dos_path[b] != ';')
            b++;
        if (b > a && b - a < DOS_LINE_MAX - 1) {
            memcpy(dirarg, dos_path + a, (b - a) * sizeof(char));
            dirarg[b - a] = '\0';
            if (dirarg[b - a - 1] != '\\')
                sappend(dirarg, "\\");
            sh_comp_dir(dirarg, comp, 1);
        }
        a = b;
        if (dos_path[a] == ';')
            a++;
    }
    sh_comp_dir("C:\\DOS\\", comp, 1);
    if (dos_in_bios() && dfs_state[DOS_DEV_BIOS] == DOS_ST_READY)
        sh_comp_dir("B:\\DOS\\", comp, 1);
    sh_comp_dir("", comp, 1);
    sh_comp_dir("", comp, 2);
    return sh_comp_n;
}

/* ---- the internal commands -------------------------------------------------- */

/* PATH shows the search path; PATH a;b sets it (also PATH=a;b); PATH ;
 * clears it. */
static void sh_cmd_path(char *tail)
{
    int i = 0, j = 0;

    while (tail[i] == ' ' || tail[i] == '\t' || tail[i] == '=')
        i++;
    if (tail[i] == '\0') {
        if (dos_path[0] == '\0')
            printf("No Path\n");
        else
            printf("PATH=%s\n", dos_path);
        return;
    }
    if (tail[i] == ';' && tail[i + 1] == '\0') {
        dos_path[0] = '\0';
        return;
    }
    while (tail[i] != '\0' && j < DOS_LINE_MAX - 1) {
        dos_path[j] = upch(tail[i]);
        j++;
        i++;
    }
    dos_path[j] = '\0';
}

/* The commands that belong to the shell itself. 1 when `cmd` was one. */
static int sh_internal(char *cmd, char *tail)
{
    if (streq(cmd, "CD") || streq(cmd, "CHDIR")) {
        cmd_cd(tail);
        return 1;
    }
    if (streq(cmd, "PATH")) {
        sh_cmd_path(tail);
        return 1;
    }
    if (streq(cmd, "SET")) {
        sh_cmd_set(tail);
        return 1;
    }
    if (streq(cmd, "PROMPT")) {
        sh_cmd_prompt(tail);
        return 1;
    }
    if (streq(cmd, "EXIT")) {
        printf("Leaving V32DOS...\n");
        v32term_flush();
        exit(0);
    }
    if (tail[0] == '\0' && cmd[0] != '\0' && cmd[slen(cmd) - 1] == ':') {
        /* a bare device name (MEM:, C:, CART:...) switches devices */
        if (dos_setcwd(cmd) < 0)
            dos_print_error();
        return 1;
    }
    return 0;
}

/* ---- the command line --------------------------------------------------------- */

static void sh_execute_simple(char *line)
{
    char cmd[32];
    char tail[DOS_LINE_MAX];
    char path[DOS_MAX_PATH + 16];
    int i, j, k, sw;

    i = 0;
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    if (line[i] == '\0')
        return;
    j = 0;
    sw = 0;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && j < 31) {
        /* DIR/W: a switch ends the command name (unless it is a path: C:/DOS/X) */
        if (line[i] == '/' && !sw) {
            for (k = 0; k < j; k++)
                if (cmd[k] == ':' || cmd[k] == '\\')
                    sw = 1;
            if (!sw)
                break;
        }
        cmd[j] = upch(line[i]);
        j++;
        i++;
    }
    cmd[j] = '\0';
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    j = 0;
    while (line[i] != '\0' && j < DOS_LINE_MAX - 1) {
        tail[j] = line[i];
        j++;
        i++;
    }
    tail[j] = '\0';

    if (!streq(cmd, "ECHO") && !streq(cmd, "SET") && !streq(cmd, "PATH"))
        dos_errorlevel = 0;             /* a command sets it (os->set_errorlevel) or fails (print_error);
                                           ECHO, SET and PATH leave it, so `echo %ERRORLEVEL%` shows it */
    if (streq(cmd, "?"))
        scopy(cmd, "HELP");             /* "?" is HELP.COM */
    if (sh_internal(cmd, tail))
        return;
    if (streq(cmd, "SHIFT") || streq(cmd, "FOR") || streq(cmd, "GOTO") || streq(cmd, "CALL") ||
        streq(cmd, "IF") || streq(cmd, "PAUSE")) {
        printf("%s works in a batch file\n", cmd);
        dos_errorlevel = 1;
        return;
    }
    if (sh_find(cmd, path)) {
        sh_exec_file(path, tail);
        return;
    }
    if (!sh_have_shell && sh_run_builtin(cmd, tail))
        return;                         /* no COMMAND.COM: the built-ins */
    printf("Bad command or file name\n");
    dos_errorlevel = 1;
}

/* A line as the prompt, a batch file or FOR gives it: FOR first (its redirections belong to the command
 * inside it), else the redirections and pipes, then the command. */
static void execute_line(char *line)
{
    int i = 0;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    if (upch(line[i]) == 'F' && upch(line[i + 1]) == 'O' && upch(line[i + 2]) == 'R' &&
        (line[i + 3] == ' ' || line[i + 3] == '\t')) {
        sh_for(line + i + 4, execute_line);
        return;
    }
    sh_redirected(line, sh_execute_simple);
}

/* A line typed at the prompt: %NAME% and %ERRORLEVEL% are replaced first, as in a batch file. */
static void sh_typed(char *line)
{
    char expanded[DOS_LINE_MAX];

    sh_expand(-1, line, expanded);
    execute_line(expanded);
}

/* ---- starting the shell ----------------------------------------------------- */

/* Is that file a COMMAND.COM (first line V32COM SHELL)? */
static int sh_check_shell(char *path)
{
    char line[DOS_LINE_MAX];
    char magic[16];
    char kind[16];
    int p = 0;

    if (!sh_exists(path) || !sh_read_line(path, line, DOS_LINE_MAX))
        return 0;
    sh_word(line, &p, magic, 16);
    sh_word(line, &p, kind, 16);
    return streq(magic, "V32COM") && streq(kind, "SHELL");
}

/* Boot, after CONFIG.SYS: find and check the command interpreter. */
static void sh_load_shell(void)
{
    char path[DOS_MAX_PATH + 16];

    sh_have_shell = 0;
    if (dos_shell_path[0] != '\0') {
        if (sh_check_shell(dos_shell_path)) {
            sh_have_shell = 1;
            printf("Command interpreter: %s\n", dos_shell_path);
            return;
        }
        printf("Bad or missing Command Interpreter: %s\n", dos_shell_path);
    } else {
        scopy(path, dfs_devname(dos_boot_dev));
        sappend(path, "\\COMMAND.COM");
        if (sh_check_shell(path)) {
            sh_have_shell = 1;
            printf("Command interpreter: %s\n", path);
            return;
        }
    }
    if (sh_check_shell("C:\\COMMAND.COM")) {
        sh_have_shell = 1;
        printf("Command interpreter: C:\\COMMAND.COM\n");
        return;
    }
    printf("No COMMAND.COM: using the built-in commands\n");
}
