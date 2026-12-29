// scratch only, included by a local line in job_tapes.cpp
static unsigned* cov_counts;
static const SpuProgram* cov_program(const SpuProgram* p) {
    static const SpuProgram* own = [&]() -> const SpuProgram* { const char* d = getenv("KZ_COV_DLL"); if (!d) return nullptr; HMODULE h = LoadLibraryA(d); if (!h) { fprintf(stderr, "no %s: %lu\n", d, GetLastError()); exit(1); } cov_counts = (unsigned*)GetProcAddress(h, "kz_cov"); return ((const SpuProgram * (*)())GetProcAddress(h, "kz_cov_program"))(); }();
    return own && !strcmp(p->name, own->name) ? own : p;
}
static void cov_write() { if (const char* o = getenv("KZ_COV_OUT")) if (cov_counts) { FILE* f = fopen(o, "wb"); fwrite(cov_counts, 4, 65536, f); fclose(f); } }
