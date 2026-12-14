#include "../include/ram.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#ifdef _WIN32
    #include <direct.h>
    #define CRIAR_DIRETORIO(path) _mkdir(path)
#else
    #include <sys/stat.h>
    #include <sys/types.h>
    #define CRIAR_DIRETORIO(path) mkdir(path, 0777)
#endif

void criarRAMVazia(RAM *ram, int tamanho) {
    ram->tamanhoEmBlocos = tamanho / 4; 
    ram->blocos = (BlocoMemoria*) malloc(sizeof(BlocoMemoria) * ram->tamanhoEmBlocos);
    
    for(int i = 0; i < ram->tamanhoEmBlocos; i++) {
        ram->blocos[i].endBloco = -1; // CORRIGIDO: Inicia como -1 indicando bloco vazio/inválido
        ram->blocos[i].atualizado = false;
        ram->blocos[i].contadorUso = 0;
        for(int j = 0; j < 4; j++) {
            ram->blocos[i].palavras[j] = 0;
        }
    }
}

void mostrarRAM(RAM *ram) {
    printf("\n===== RAM (Por Blocos de 4 Palavras) =====\n");
    for(int i = 0; i < ram->tamanhoEmBlocos; i++) {
        if(ram->blocos[i].endBloco != -1) {
            printf("Bloco [%d] -> [%d, %d, %d, %d]\n", ram->blocos[i].endBloco, 
                   ram->blocos[i].palavras[0], ram->blocos[i].palavras[1], 
                   ram->blocos[i].palavras[2], ram->blocos[i].palavras[3]);
        }
    }
    printf("==========================================\n");
}

void destruirRAM(RAM *ram) {
    if(ram->blocos != NULL) {
        free(ram->blocos);
        ram->blocos = NULL;
    }
    ram->tamanhoEmBlocos = 0;
}

void inicializarDisco(int tamanhoTotalHD) {
    int totalBlocosHD = tamanhoTotalHD / 4;
    char nomeArquivo[50];
    // Cria a pasta caso ainda não exista
    if(CRIAR_DIRETORIO("disco") != 0 && errno != EEXIST) {
        perror("Erro ao criar diretorio do disco");
        return;
    }
    // Inicializa os arquivos dos blocos
    for(int i = 0; i < totalBlocosHD; i++) {
        sprintf(nomeArquivo, "disco/bloco_%d.txt", i);
        FILE *arq = fopen(nomeArquivo, "w");
        if(arq == NULL) {
            printf("[ERRO DISCO] Nao foi possivel criar %s.\n",nomeArquivo);
            continue;
        }
        fprintf(arq, "0 0 0 0");
        fclose(arq);
    }
    printf("[DISCO] Memoria Externa inicializada com %d blocos.\n",totalBlocosHD);
}

// Busca o arquivo do bloco correspondente e lê suas 4 palavras
void lerBlocoDoDisco(int endBloco, BlocoMemoria *blocoDestino) {
    char nomeArquivo[60];
    sprintf(nomeArquivo, "disco/bloco_%d.txt", endBloco);
    
    FILE *arq = fopen(nomeArquivo, "r");
    
    if (arq == NULL) {
        for(int i = 0; i < 4; i++) {
            blocoDestino->palavras[i] = 0; 
        }
        escreverBlocoNoDisco(endBloco, blocoDestino); 
    } else {
        fscanf(arq, "%d %d %d %d", 
               &blocoDestino->palavras[0], &blocoDestino->palavras[1], 
               &blocoDestino->palavras[2], &blocoDestino->palavras[3]);
        fclose(arq);
    }
}

// Abre o arquivo do bloco e sobrescreve com as palavras atualizadas
void escreverBlocoNoDisco(int endBloco, BlocoMemoria *blocoOrigem) {
    char nomeArquivo[60];
    sprintf(nomeArquivo, "disco/bloco_%d.txt", endBloco); 
    
    FILE *arq = fopen(nomeArquivo, "w");
    if (arq != NULL) {
        fprintf(arq, "%d %d %d %d", 
                blocoOrigem->palavras[0], blocoOrigem->palavras[1], 
                blocoOrigem->palavras[2], blocoOrigem->palavras[3]);
        fclose(arq);
    } else {
        printf("[ERRO DISCO] Nao foi possivel escrever no bloco %d.\n", endBloco);
    }
}