
#include "../include/mmu.h"
#include "../include/ram.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

// Limpa uma posição da cache
static void limparBloco(BlocoMemoria *bloco) {
    bloco->endBloco = -1;
    bloco->atualizado = false;
    bloco->contadorUso = 0;

    for(int i = 0; i < 4; i++) {
        bloco->palavras[i] = 0;
    }
}

// Copia todas as informações de um bloco
static void copiarBloco(BlocoMemoria *origem,
                        BlocoMemoria *destino) {
    destino->endBloco = origem->endBloco;
    destino->atualizado = origem->atualizado;
    destino->contadorUso = origem->contadorUso;

    for(int i = 0; i < 4; i++) {
        destino->palavras[i] = origem->palavras[i];
    }
}

// Procura um bloco em uma memória
static int buscarNaCache(BlocoMemoria *cache,
                         int tamanho,
                         int endBloco) {
    for(int i = 0; i < tamanho; i++) {
        if(cache[i].endBloco == endBloco)
            return i;
    }

    return -1;
}

// Inicializa a MMU
MMU* inicializarMMU(int t1, int t2, int t3) {
    MMU* mmu = malloc(sizeof(MMU));

    if(mmu == NULL)
        return NULL;

    mmu->tamC1 = t1;
    mmu->tamC2 = t2;
    mmu->tamC3 = t3;

    mmu->c1 = malloc(t1 * sizeof(BlocoMemoria));
    mmu->c2 = malloc(t2 * sizeof(BlocoMemoria));
    mmu->c3 = malloc(t3 * sizeof(BlocoMemoria));

    if((t1 > 0 && mmu->c1 == NULL) ||
       (t2 > 0 && mmu->c2 == NULL) ||
       (t3 > 0 && mmu->c3 == NULL)) {
        free(mmu->c1);
        free(mmu->c2);
        free(mmu->c3);
        free(mmu);
        return NULL;
    }

    for(int i = 0; i < t1; i++)
        limparBloco(&mmu->c1[i]);

    for(int i = 0; i < t2; i++)
        limparBloco(&mmu->c2[i]);

    for(int i = 0; i < t3; i++)
        limparBloco(&mmu->c3[i]);

    mmu->hitsC1 = mmu->missesC1 = 0;
    mmu->hitsC2 = mmu->missesC2 = 0;
    mmu->hitsC3 = mmu->missesC3 = 0;

    mmu->acessosRAM = 0;
    mmu->hitsRAM = 0;
    mmu->missesRAM = 0;
    mmu->acessosDisco = 0;

    mmu->custoTotal = 0;
    mmu->relogioLRU = 0;

    return mmu;
}

void liberarMMU(MMU* mmu) {
    if(mmu == NULL)
        return;

    free(mmu->c1);
    free(mmu->c2);
    free(mmu->c3);
    free(mmu);
}

// Salva um bloco que saiu da C3 na RAM
static void salvarNaRAM(MMU *mmu,
                        RAM *ram,
                        BlocoMemoria *bloco) {
    if(ram->tamanhoEmBlocos <= 0)
        return;

    int idx = buscarNaCache(
        ram->blocos,
        ram->tamanhoEmBlocos,
        bloco->endBloco
    );

    // Se o bloco já existe na RAM, atualiza sua cópia
    if(idx != -1) {
        copiarBloco(bloco, &ram->blocos[idx]);
        return;
    }

    // Procura uma posição vazia
    for(int i = 0; i < ram->tamanhoEmBlocos; i++) {
        if(ram->blocos[i].endBloco == -1) {
            idx = i;
            break;
        }
    }

    // Se a RAM estiver cheia, aplica LRU
    if(idx == -1) {
        idx = 0;

        for(int i = 1; i < ram->tamanhoEmBlocos; i++) {
            if(ram->blocos[i].contadorUso <
               ram->blocos[idx].contadorUso) {
                idx = i;
            }
        }

        // Write-back: RAM -> Disco
        if(ram->blocos[idx].atualizado &&
           ram->blocos[idx].endBloco != -1) {

            escreverBlocoNoDisco(
                ram->blocos[idx].endBloco,
                &ram->blocos[idx]
            );

            mmu->acessosDisco++;
            mmu->custoTotal += 10000;
        }
    }

    copiarBloco(bloco, &ram->blocos[idx]);
}

// Insere um bloco em determinado nível.
// nivel 0 = C1, nivel 1 = C2, nivel 2 = C3.
static void levarParaCache(MMU *mmu, RAM *ram, int nivel, BlocoMemoria *blocoEntrada) {
    BlocoMemoria novo;
    copiarBloco(blocoEntrada, &novo);

    BlocoMemoria *cache;
    int tamanho;

    if(nivel == 0) {
        cache = mmu->c1;
        tamanho = mmu->tamC1;
    }
    else if(nivel == 1) {
        cache = mmu->c2;
        tamanho = mmu->tamC2;
    }
    else {
        cache = mmu->c3;
        tamanho = mmu->tamC3;
    }

    if(tamanho <= 0) {
        if(nivel < 2)
            levarParaCache(mmu, ram, nivel + 1, &novo);
        else
            salvarNaRAM(mmu, ram, &novo);

        return;
    }

    // Verifica se o bloco já está no destino
    int existente = buscarNaCache(
        cache, tamanho, novo.endBloco);

    if(existente != -1) {
        copiarBloco(&novo, &cache[existente]);
        return;
    }

    // Procura posição vazia
    int posicao = -1;
    for(int i = 0; i < tamanho; i++) {
        if(cache[i].endBloco == -1) {
            posicao = i;
            break;
        }
    }

    // Se não houver espaço, aplica LRU
    if(posicao == -1) {
        posicao = 0;

        for(int i = 1; i < tamanho; i++) {
            if(cache[i].contadorUso <
               cache[posicao].contadorUso) {
                posicao = i;
            }
        }

        BlocoMemoria expulso;
        copiarBloco(&cache[posicao], &expulso);

        // O bloco expulso desce um nível
        if(nivel < 2) {
            levarParaCache(
                mmu, ram, nivel + 1, &expulso
            );
        }
        else {
            salvarNaRAM(mmu, ram, &expulso);
        }
    }

    // Insere o bloco novo
    copiarBloco(&novo, &cache[posicao]);
}

// Promove um bloco e remove sua cópia da origem
static void promoverBloco(MMU *mmu, RAM *ram, int nivelOrigem, int idxOrigem) {
    BlocoMemoria *origem;

    if(nivelOrigem == 1)
        origem = mmu->c2;
    else
        origem = mmu->c3;

    // Guarda o bloco antes de limpar a origem
    BlocoMemoria bloco;
    copiarBloco(&origem[idxOrigem], &bloco);

    // Remove da cache anterior
    limparBloco(&origem[idxOrigem]);

    // Insere no nível superior
    levarParaCache(
        mmu,
        ram,
        nivelOrigem - 1,
        &bloco );
}

// Busca nas caches, RAM e disco
int buscarNasMemorias(MMU *mmu, int enderecoGlobal, bool isEscrita, int valorEscrita, RAM *ram) {
    int endBloco = enderecoGlobal / 4;
    int offset = enderecoGlobal % 4;

    mmu->relogioLRU++;

    // =========================
    // C1
    // =========================

    int idx = buscarNaCache(mmu->c1, mmu->tamC1, endBloco);

    if(idx != -1) {
        mmu->hitsC1++;
        mmu->custoTotal += 1;

        mmu->c1[idx].contadorUso = mmu->relogioLRU;

        if(isEscrita) {
            mmu->c1[idx].palavras[offset] = valorEscrita;
            mmu->c1[idx].atualizado = true;
        }

        return mmu->c1[idx].palavras[offset];
    }

    mmu->missesC1++;

    // =========================
    // C2
    // =========================

    idx = buscarNaCache(mmu->c2, mmu->tamC2, endBloco);

    if(idx != -1) {
        mmu->hitsC2++;
        mmu->custoTotal += 10;

        mmu->c2[idx].contadorUso = mmu->relogioLRU;

        if(isEscrita) {
            mmu->c2[idx].palavras[offset] = valorEscrita;
            mmu->c2[idx].atualizado = true;
        }

        int valor = mmu->c2[idx].palavras[offset];

        // C2 -> C1
        promoverBloco(mmu, ram, 1, idx);

        return valor;
    }

    mmu->missesC2++;

    // =========================
    // C3
    // =========================

    idx = buscarNaCache(mmu->c3, mmu->tamC3, endBloco);

    if(idx != -1) {
        mmu->hitsC3++;
        mmu->custoTotal += 100;

        mmu->c3[idx].contadorUso = mmu->relogioLRU;

        if(isEscrita) {
            mmu->c3[idx].palavras[offset] = valorEscrita;
            mmu->c3[idx].atualizado = true;
        }

        int valor = mmu->c3[idx].palavras[offset];

        // C3 -> C2
        promoverBloco(mmu, ram, 2, idx);

        // Localiza o bloco na C2 para promovê-lo
        int idxC2 = buscarNaCache(
            mmu->c2, mmu->tamC2, endBloco
        );

        // C2 -> C1
        if(idxC2 != -1) {
            promoverBloco(mmu, ram, 1, idxC2);
        }

        return valor;
    }

    mmu->missesC3++;

    // =========================
    // RAM
    // =========================

    mmu->acessosRAM++;

    int idxRam = buscarNaCache(ram->blocos,ram->tamanhoEmBlocos,endBloco);
    if(idxRam != -1) {

        // RAM HIT
        mmu->hitsRAM++;
        mmu->custoTotal += 1000;

        ram->blocos[idxRam].contadorUso =
            mmu->relogioLRU;

    }
    else {

        // RAM MISS -> DISCO
        mmu->missesRAM++;
        mmu->acessosDisco++;
        mmu->custoTotal += 10000;

        if(ram->tamanhoEmBlocos <= 0)
            return 0;

        // Procura posição vazia na RAM
        idxRam = -1;

        for(int i = 0; i < ram->tamanhoEmBlocos; i++) {
            if(ram->blocos[i].endBloco == -1) {
                idxRam = i;
                break;
            }
        }

        // RAM cheia: aplica LRU
        if(idxRam == -1) {
            idxRam = 0;

            for(int i = 1; i < ram->tamanhoEmBlocos; i++) {
                if(ram->blocos[i].contadorUso <
                   ram->blocos[idxRam].contadorUso) {
                    idxRam = i;
                }
            }

            // Write-back: RAM -> Disco
            if(ram->blocos[idxRam].atualizado &&
               ram->blocos[idxRam].endBloco != -1) {

                escreverBlocoNoDisco(
                    ram->blocos[idxRam].endBloco,
                    &ram->blocos[idxRam]
                );

                mmu->acessosDisco++;
                mmu->custoTotal += 10000;
            }
        }

        // Carrega do disco para a RAM
        lerBlocoDoDisco(
            endBloco,
            &ram->blocos[idxRam]
        );

        ram->blocos[idxRam].endBloco = endBloco;
        ram->blocos[idxRam].atualizado = false;
        ram->blocos[idxRam].contadorUso =
            mmu->relogioLRU;
    }

    // Bloco encontrado na RAM
    BlocoMemoria *blocoRAM = &ram->blocos[idxRam];

    if(isEscrita) {
        blocoRAM->palavras[offset] = valorEscrita;
        blocoRAM->atualizado = true;
    }

    int valor = blocoRAM->palavras[offset];

    // RAM -> C3
    levarParaCache(mmu, ram, 2, blocoRAM);

    int idxC3 = buscarNaCache(
        mmu->c3, mmu->tamC3, endBloco
    );

    // C3 -> C2
    if(idxC3 != -1) {
        promoverBloco(mmu, ram, 2, idxC3);
    }

    int idxC2 = buscarNaCache(
        mmu->c2, mmu->tamC2, endBloco
    );

    // C2 -> C1
    if(idxC2 != -1) {
        promoverBloco(mmu, ram, 1, idxC2);
    }

    return valor;
}

// Exibe estatísticas
void imprimirEstatisticas(MMU *mmu) {

    int t1 = mmu->hitsC1 + mmu->missesC1;
    int t2 = mmu->hitsC2 + mmu->missesC2;
    int t3 = mmu->hitsC3 + mmu->missesC3;

    int tRam = mmu->hitsRAM + mmu->missesRAM;

    double porcC1 = t1 > 0 ?
        (double)mmu->hitsC1 / t1 * 100 : 0;

    double porcC2 = t2 > 0 ?
        (double)mmu->hitsC2 / t2 * 100 : 0;

    double porcC3 = t3 > 0 ?
        (double)mmu->hitsC3 / t3 * 100 : 0;

    double porcRAM = tRam > 0 ?
        (double)mmu->hitsRAM / tRam * 100 : 0;

    printf("\n========== ESTATISTICAS DA MEMORIA ==========\n");

    printf("C1 Hit: %6.2f%%\n", porcC1);
    printf("C2 Hit: %6.2f%%\n", porcC2);
    printf("C3 Hit: %6.2f%%\n", porcC3);
    printf("RAM Hit: %6.2f%%\n", porcRAM);

    printf("Acessos RAM: %d\n", mmu->acessosRAM);
    printf("Hits RAM: %d\n", mmu->hitsRAM);
    printf("Misses RAM: %d\n", mmu->missesRAM);
    printf("Acessos Disco: %d\n", mmu->acessosDisco);

    printf("Custo Total: %d\n", mmu->custoTotal);

    printf("=============================================\n");
}
