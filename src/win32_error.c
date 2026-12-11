// Windows-specific error dialog (compiled only on Windows)
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOMINMAX
#include <windows.h>
#include <stdio.h>

void ShowAssetErrorDialog(const char* assetPath) {
    char msg[512];
    snprintf(msg, sizeof(msg),
        "File asset non trovato: %s\n\n"
        "La cartella 'assets/' deve stare accanto all'.exe.\n\n"
        "Scarica il pacchetto completo dalla pagina Releases GitHub.",
        assetPath);
    MessageBoxA(NULL, msg, "Errore - Asset mancanti", MB_ICONERROR | MB_OK);
}
#else
void ShowAssetErrorDialog(const char* assetPath) {
    (void)assetPath;
    // Su Linux/Mac stampa solo su console
    fprintf(stderr, "ERRORE: Asset non trovato: %s\n", assetPath);
    fprintf(stderr, "La cartella 'assets/' deve stare accanto all'eseguibile.\n");
}
#endif