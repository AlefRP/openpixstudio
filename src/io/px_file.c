#include "io/px_file.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static bool to_wide(const char *s, wchar_t *out, int count) {
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, out, count) > 0;
}
#else
#include <unistd.h>
#endif

FILE *px_fopen(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t wpath[2048], wmode[16];
    if (!to_wide(path, wpath, (int)PX_ARRAY_LEN(wpath)) || !to_wide(mode, wmode, (int)PX_ARRAY_LEN(wmode)))
        return NULL;
    return _wfopen(wpath, wmode);
#else
    return fopen(path, mode);
#endif
}

bool px_remove_file(const char *path) {
#ifdef _WIN32
    wchar_t wpath[2048];
    return to_wide(path, wpath, (int)PX_ARRAY_LEN(wpath)) && _wremove(wpath) == 0;
#else
    return remove(path) == 0;
#endif
}

uint8_t *px_read_file(const char *path, size_t *size) {
    FILE *f = px_fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *data = NULL;
    long len = -1;
    if (fseek(f, 0, SEEK_END) == 0) len = ftell(f);
    /* o arquivo inteiro vai para a memória: maior que o orçamento, nem começa */
    if (len >= 0 && px_budget_allows((size_t)len) && fseek(f, 0, SEEK_SET) == 0) {
        data = px_malloc((size_t)len);
        if (fread(data, 1, (size_t)len, f) != (size_t)len) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    if (data) *size = (size_t)len;
    return data;
}

bool px_write_file(const char *path, const void *data, size_t size) {
    FILE *f = px_fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size && fflush(f) == 0;
    return (fclose(f) == 0) && ok;
}

/* Troca `to` por `from` numa operação só (no mesmo diretório, logo no mesmo volume). */
static bool replace_file(const char *from, const char *to) {
#ifdef _WIN32
    wchar_t wfrom[2048], wto[2048];
    return to_wide(from, wfrom, (int)PX_ARRAY_LEN(wfrom)) && to_wide(to, wto, (int)PX_ARRAY_LEN(wto)) &&
           MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(from, to) == 0;
#endif
}

static unsigned long process_id(void) {
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

/* Cria `path` só se ele ainda não existir ("x" do C11): nunca sobrescreve um
 * arquivo do usuário nem o temporário de outra gravação em andamento. */
static bool write_new_file(const char *path, const void *data, size_t size) {
    FILE *f = px_fopen(path, "wbx");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size && fflush(f) == 0;
    ok = (fclose(f) == 0) && ok;
    if (!ok) px_remove_file(path);
    return ok;
}

#define ATOMIC_WRITE_ATTEMPTS 16

/* Temporário `<caminho>-<pid>-<n>.tmp` no mesmo diretório: duas gravações (do mesmo
 * processo ou de processos diferentes) nunca dividem o temporário. A contagem só
 * avança na thread da UI, como o resto do estado do editor. */
bool px_write_file_atomic(const char *path, const void *data, size_t size) {
    static unsigned serial;
    const size_t length = strlen(path) + 48u;
    char *temporary = px_malloc(length);
    bool ok = false;
    for (int attempt = 0; attempt < ATOMIC_WRITE_ATTEMPTS && !ok; ++attempt) {
        snprintf(temporary, length, "%s-%lu-%u.tmp", path, process_id(), ++serial);
        errno = 0;
        if (!write_new_file(temporary, data, size)) {
            if (errno == EEXIST) continue; /* nome ocupado: tenta o próximo */
            break;                         /* pasta inexistente, disco cheio etc. */
        }
        ok = replace_file(temporary, path);
        if (!ok) {
            px_remove_file(temporary);
            break; /* o temporário foi gravado; quem falhou foi a troca, outro nome não muda isso */
        }
    }
    free(temporary);
    return ok;
}

bool px_path_has_ext(const char *path, const char *ext) {
    size_t n = strlen(path), m = strlen(ext);
    if (m > n) return false;
    for (size_t i = 0; i < m; ++i)
        if (tolower((unsigned char)path[n - m + i]) != tolower((unsigned char)ext[i])) return false;
    return true;
}

const char *px_path_basename(const char *path) {
    const char *base = path;
    for (const char *p = path; *p; ++p)
        if (*p == '/' || *p == '\\') base = p + 1;
    return base;
}

void px_set_error(char *err, size_t err_size, const char *fmt, ...) {
    if (!err || !err_size) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, err_size, fmt, ap);
    va_end(ap);
}

/* Orçamento de memória para leitura/decodificação de arquivos. O override só é
 * usado pelos testes; 0 volta ao cálculo automático da RAM física. */
static size_t memory_budget_override;

size_t px_memory_budget(void) {
    if (memory_budget_override) return memory_budget_override;
    size_t physical = 0;
#ifdef _WIN32
    MEMORYSTATUSEX status;
    status.dwLength = (DWORD)sizeof status;
    if (GlobalMemoryStatusEx(&status)) physical = (size_t)status.ullTotalPhys;
#else
    long pages = sysconf(_SC_PHYS_PAGES), page_size = sysconf(_SC_PAGESIZE);
    if (pages > 0 && page_size > 0) physical = (size_t)pages * (size_t)page_size;
#endif
    size_t budget = physical - physical / 4; /* 3/4 da RAM física */
    static const size_t floor_bytes = (size_t)256 * 1024 * 1024;
    return budget < floor_bytes ? floor_bytes : budget;
}

bool px_budget_allows(size_t bytes) { return bytes <= px_memory_budget(); }

void px_memory_budget_set(size_t bytes) { memory_budget_override = bytes; }
