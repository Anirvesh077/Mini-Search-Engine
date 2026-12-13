/*
 * MINI SEARCH ENGINE
 * A small terminal-based search engine written in C.
 *
 * Features:
 *   - Searches .txt files inside a "documents" folder
 *   - Ranks results by matching query-word frequency
 *   - Highlights matching terms in result snippets
 *   - Coloured terminal interface (ANSI; Windows 10/11 supported)
 *
 * Build:
 *   Windows (MinGW): gcc mini_search.c -o mini_search.exe
 *   Linux/macOS:     gcc mini_search.c -o mini_search
 *
 * Run:
 *   Windows: .\mini_search.exe
 *   Linux:   ./mini_search
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#ifdef _WIN32
#include <windows.h>
#endif

#define MAX_DOCS       200
#define MAX_PATH_LEN   512
#define MAX_TITLE      256
#define MAX_CONTENT    20000
#define MAX_QUERY      256
#define MAX_WORDS      32
#define SNIPPET_LEN    190

/* ANSI colour palette */
#define RESET   "\033[0m"
#define BOLD    "\033[1m"
#define DIM     "\033[2m"
#define CYAN    "\033[96m"
#define BLUE    "\033[94m"
#define GREEN   "\033[92m"
#define YELLOW  "\033[93m"
#define MAGENTA "\033[95m"
#define RED     "\033[91m"
#define WHITE   "\033[97m"
#define GRAY    "\033[90m"

typedef struct {
    char path[MAX_PATH_LEN];
    char title[MAX_TITLE];
    char content[MAX_CONTENT];
    int score;
} Document;

static Document docs[MAX_DOCS];
static int doc_count = 0;

void enable_terminal_colours(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
}

void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

int has_txt_extension(const char *name) {
    size_t n = strlen(name);
    return n >= 4 &&
        tolower((unsigned char)name[n - 4]) == '.' &&
        tolower((unsigned char)name[n - 3]) == 't' &&
        tolower((unsigned char)name[n - 2]) == 'x' &&
        tolower((unsigned char)name[n - 1]) == 't';
}

void title_from_filename(const char *filename, char *title, size_t size) {
    snprintf(title, size, "%s", filename);
    char *dot = strrchr(title, '.');
    if (dot) *dot = '\0';
    for (char *p = title; *p; ++p) {
        if (*p == '_' || *p == '-') *p = ' ';
    }
}

int load_documents(const char *folder) {
    DIR *dir = opendir(folder);
    if (!dir) return 0;

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && doc_count < MAX_DOCS) {
        if (!has_txt_extension(entry->d_name)) continue;

        char fullpath[MAX_PATH_LEN];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", folder, entry->d_name);

        struct stat st;
        if (stat(fullpath, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        FILE *fp = fopen(fullpath, "rb");
        if (!fp) continue;

        Document *d = &docs[doc_count];
        memset(d, 0, sizeof(*d));
        snprintf(d->path, sizeof(d->path), "%s", fullpath);
        title_from_filename(entry->d_name, d->title, sizeof(d->title));

        size_t bytes = fread(d->content, 1, sizeof(d->content) - 1, fp);
        d->content[bytes] = '\0';
        fclose(fp);

        if (bytes > 0) doc_count++;
    }

    closedir(dir);
    return doc_count;
}

void make_lower_copy(const char *src, char *dst, size_t size) {
    size_t i = 0;
    while (src[i] && i + 1 < size) {
        dst[i] = (char)tolower((unsigned char)src[i]);
        i++;
    }
    dst[i] = '\0';
}

int split_query(const char *query, char words[MAX_WORDS][MAX_QUERY]) {
    char copy[MAX_QUERY];
    snprintf(copy, sizeof(copy), "%s", query);

    int count = 0;
    char *p = copy;

    while (*p && count < MAX_WORDS) {
        while (*p && !isalnum((unsigned char)*p)) p++;
        if (!*p) break;

        int j = 0;
        while (*p && (isalnum((unsigned char)*p) || *p == '_')) {
            if (j < MAX_QUERY - 1) {
                words[count][j++] = (char)tolower((unsigned char)*p);
            }
            p++;
        }
        words[count][j] = '\0';
        if (j > 0) count++;
    }
    return count;
}

int count_occurrences(const char *text, const char *word) {
    int count = 0;
    size_t word_len = strlen(word);
    if (word_len == 0) return 0;

    const char *p = text;
    while ((p = strstr(p, word)) != NULL) {
        int left_ok = (p == text) || !isalnum((unsigned char)p[-1]);
        int right_ok = !isalnum((unsigned char)p[word_len]);
        if (left_ok && right_ok) count++;
        p += word_len;
    }
    return count;
}

int score_document(Document *d, char words[MAX_WORDS][MAX_QUERY], int word_count) {
    char body_lower[MAX_CONTENT];
    char title_lower[MAX_TITLE];
    make_lower_copy(d->content, body_lower, sizeof(body_lower));
    make_lower_copy(d->title, title_lower, sizeof(title_lower));

    int score = 0;
    int matched_words = 0;

    for (int i = 0; i < word_count; i++) {
        int body_hits = count_occurrences(body_lower, words[i]);
        int title_hits = count_occurrences(title_lower, words[i]);

        if (body_hits > 0 || title_hits > 0) matched_words++;
        score += body_hits + title_hits * 5;
    }

    /* Reward documents that match more distinct query words. */
    score += matched_words * 3;
    return matched_words == 0 ? 0 : score;
}

void make_snippet(const char *content, char *out, size_t out_size,
                  char words[MAX_WORDS][MAX_QUERY], int word_count) {
    size_t start = 0;
    int found = 0;

    for (int i = 0; i < word_count && !found; i++) {
        char lower[MAX_CONTENT];
        make_lower_copy(content, lower, sizeof(lower));
        char *hit = strstr(lower, words[i]);
        if (hit) {
            size_t pos = (size_t)(hit - lower);
            start = pos > 55 ? pos - 55 : 0;
            found = 1;
        }
    }

    size_t len = strlen(content);
    if (start > len) start = 0;

    size_t copy_len = len - start;
    if (copy_len > out_size - 1) copy_len = out_size - 1;
    memcpy(out, content + start, copy_len);
    out[copy_len] = '\0';

    /* Keep snippets on one line. */
    for (size_t i = 0; out[i]; i++) {
        if (out[i] == '\n' || out[i] == '\r' || out[i] == '\t') out[i] = ' ';
    }
    if (start > 0 && out_size > 4) {
        size_t n = strlen(out);
        if (n + 3 < out_size) {
            memmove(out + 3, out, n + 1);
            memcpy(out, "...", 3);
        }
    }
}

void print_highlighted(const char *text, char words[MAX_WORDS][MAX_QUERY],
                       int word_count) {
    char lower[SNIPPET_LEN + 1];
    size_t n = strlen(text);
    if (n > SNIPPET_LEN) n = SNIPPET_LEN;
    memcpy(lower, text, n);
    lower[n] = '\0';

    for (size_t i = 0; i < n;) {
        int matched = 0;
        for (int w = 0; w < word_count; w++) {
            size_t wl = strlen(words[w]);
            if (wl && i + wl <= n) {
                size_t k = 0;
                while (k < wl &&
                       tolower((unsigned char)text[i + k]) == words[w][k]) k++;
                if (k == wl) {
                    printf("%s%s", YELLOW BOLD, text + i);
                    /* Print just the matched word, not the remaining snippet. */
                    for (size_t x = 0; x < wl; x++) putchar(text[i + x]);
                    printf("%s", RESET);
                    i += wl;
                    matched = 1;
                    break;
                }
            }
        }
        if (!matched) putchar(text[i++]);
    }
}

void show_banner(void) {
    printf("\n");
    printf(CYAN BOLD "  __  __ _       _     ____                      _     \n" RESET);
    printf(CYAN BOLD " |  \\/  (_)_ __ (_)   / ___|  ___  __ _ _ __ ___| |__  \n" RESET);
    printf(BLUE BOLD " | |\\/| | | '_ \\| |   \\___ \\ / _ \\/ _` | '__/ __| '_ \\ \n" RESET);
    printf(BLUE BOLD " | |  | | | | | | |    ___) |  __/ (_| | | | (__| | | |\n" RESET);
    printf(MAGENTA BOLD " |_|  |_|_|_| |_|_|   |____/ \\___|\\__,_|_|  \\___|_| |_|\n" RESET);
    printf(GRAY "                 C TERMINAL SEARCH ENGINE\n" RESET);
    printf(GRAY "  ----------------------------------------------------\n\n" RESET);
}

void show_help(void) {
    printf("\n" CYAN BOLD "HOW TO USE\n" RESET);
    printf("  " GREEN "1." RESET " Put .txt files inside the " YELLOW "documents" RESET " folder.\n");
    printf("  " GREEN "2." RESET " Type one or more words and press Enter.\n");
    printf("  " GREEN "3." RESET " Results are ranked by relevance.\n");
    printf("  " GREEN "4." RESET " Type " YELLOW ":help" RESET " for help or " YELLOW ":quit" RESET " to exit.\n\n");
}

void search(const char *query) {
    char words[MAX_WORDS][MAX_QUERY] = {{0}};
    int word_count = split_query(query, words);

    if (word_count == 0) {
        printf(RED "  Please enter at least one searchable word.\n" RESET);
        return;
    }

    for (int i = 0; i < doc_count; i++) {
        docs[i].score = score_document(&docs[i], words, word_count);
    }

    /* Sort matching documents by score (descending). */
    int order[MAX_DOCS];
    int result_count = 0;
    for (int i = 0; i < doc_count; i++) {
        if (docs[i].score > 0) order[result_count++] = i;
    }

    for (int i = 0; i < result_count; i++) {
        for (int j = i + 1; j < result_count; j++) {
            if (docs[order[j]].score > docs[order[i]].score) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    printf("\n" GRAY "  Search: " RESET BOLD WHITE "\"%s\"" RESET "\n", query);
    printf(GRAY "  ----------------------------------------------------\n" RESET);

    if (result_count == 0) {
        printf("\n  " RED BOLD "No results found." RESET " Try different keywords.\n\n");
        return;
    }

    printf("  " GREEN BOLD "%d result(s) found" RESET "\n\n", result_count);

    for (int r = 0; r < result_count; r++) {
        Document *d = &docs[order[r]];
        char snippet[SNIPPET_LEN + 1];
        make_snippet(d->content, snippet, sizeof(snippet), words, word_count);

        printf("  " CYAN BOLD "[%02d] %s" RESET, r + 1, d->title);
        printf("  " MAGENTA "relevance: %d" RESET "\n", d->score);
        printf("       ");
        print_highlighted(snippet, words, word_count);
        printf("\n  " GRAY "       %s" RESET "\n\n", d->path);
    }
}

int main(void) {
    enable_terminal_colours();

    /* Create the documents folder if it does not exist. */
#ifdef _WIN32
    _mkdir("documents");
#else
    mkdir("documents", 0755);
#endif

    show_banner();
    doc_count = load_documents("documents");

    printf("  " GREEN "●" RESET " Engine status: " GREEN BOLD "READY" RESET "\n");
    printf("  "CYAN "●" RESET " Documents indexed: " BOLD "%d" RESET "\n", doc_count);
    printf("  "GRAY "● Search source: ./documents/*.txt\n\n" RESET);

    if (doc_count == 0) {
        printf("  " YELLOW "Your documents folder is empty." RESET "\n");
        printf("  Add a few .txt files to the " CYAN "documents" RESET " folder,\n");
        printf("  then restart the program to index them.\n");
        show_help();
    }

    char query[MAX_QUERY];
    while (1) {
        printf(CYAN BOLD "  minisearch " RESET GRAY "» " RESET);
        if (!fgets(query, sizeof(query), stdin)) break;
        trim_newline(query);

        if (strcmp(query, ":quit") == 0 || strcmp(query, ":q") == 0) {
            printf("\n  " GREEN "Thanks for searching. Goodbye!\n\n" RESET);
            break;
        }
        if (strcmp(query, ":help") == 0) {
            show_help();
            continue;
        }
        if (query[0] == '\0') continue;

        search(query);
    }

    return 0;
}
