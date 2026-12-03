#include "../include/mmu.h"
#include <stdio.h>
#include <stdlib.h>

// cria e configura a estrutura da MMU(UCM)
MMU* inicializarMMU(int t1, int t2, int t3) {
    MMU* mmu = (MMU*) malloc(sizeof(MMU));
    mmu->tamC1 = t1; mmu->tamC2 = t2; mmu->tamC3 = t3;
    
    mmu->c1 = (BlocoMemoria*) malloc(t1 * sizeof(BlocoMemoria));
    mmu->c2 = (BlocoMemoria*) malloc(t2 * sizeof(BlocoMemoria));
    mmu->c3 = (BlocoMemoria*) malloc(t3 * sizeof(BlocoMemoria));
    
    for(int i = 0; i < t1; i++) mmu->c1[i].endBloco = -1;
    for(int i = 0; i < t2; i++) mmu->c2[i].endBloco = -1;
    for(int i = 0; i < t3; i++) mmu->c3[i].endBloco = -1;
    
    mmu->hitsC1 = mmu->missesC1 = 0;
    mmu->hitsC2 = mmu->missesC2 = 0;
    mmu->hitsC3 = mmu->missesC3 = 0;
    
    // --- ZERANDO CONTADORES TP3 ---
    mmu->acessosRAM = mmu->hitsRAM = mmu->missesRAM = 0;
    mmu->acessosDisco = 0;
    
    mmu->custoTotal = 0;
    mmu->relogioLRU = 0;
    
    return mmu;
}

void liberarMMU(MMU* mmu) {
    free(mmu->c1);
    free(mmu->c2);
    free(mmu->c3);
    free(mmu);
}

static int buscarNaCache(BlocoMemoria* cache, int tamanho, int endBloco) {
    for(int i = 0; i < tamanho; i++) {
        if(cache[i].endBloco == endBloco) return i;
    }
    return -1;
}

static void copiarBloco(BlocoMemoria* origem, BlocoMemoria* destino) {
    destino->endBloco = origem->endBloco;
    destino->atualizado = origem->atualizado;
    destino->contadorUso = origem->contadorUso;
    for(int i = 0; i < 4; i++) {
        destino->palavras[i] = origem->palavras[i];
    }
}

static void levarParaCache(BlocoMemoria* cache, int tamanho, BlocoMemoria* blocoSubindo, BlocoMemoria* ram, int tamRamEmBlocos, unsigned long long relogio) {
    int idx = buscarNaCache(cache, tamanho, blocoSubindo->endBloco);
    if(idx != -1) {
        // Se o bloco subindo estiver atualizado, garante que a cópia na cache também fique
        if (blocoSubindo->atualizado) {
            cache[idx].atualizado = true;
            for(int i = 0; i < 4; i++) cache[idx].palavras[i] = blocoSubindo->palavras[i];
        }
        cache[idx].contadorUso = relogio;
        return;
    }
    
    // Procura vaga vazia
    for(int i = 0; i < tamanho; i++) {
        if(cache[i].endBloco == -1) {
            copiarBloco(blocoSubindo, &cache[i]);
            cache[i].contadorUso = relogio;
            return;
        }
    }
    
    int lruIdx = 0;
    unsigned long long menorUso = cache[0].contadorUso;
    for(int i = 1; i < tamanho; i++) {
        if(cache[i].contadorUso < menorUso) {
            menorUso = cache[i].contadorUso;
            lruIdx = i;
        }
    }
    
    // WRITE-BACK CACHE -> RAM
    if(cache[lruIdx].atualizado && cache[lruIdx].endBloco != -1) {
        int idxRam = buscarNaCache(ram, tamRamEmBlocos, cache[lruIdx].endBloco); 
        if(idxRam != -1) {
            copiarBloco(&cache[lruIdx], &ram[idxRam]);
            ram[idxRam].atualizado = true; // Sinaliza que a RAM agora tem um bloco modificado
        }
    }
    
    copiarBloco(blocoSubindo, &cache[lruIdx]);
    cache[lruIdx].contadorUso = relogio;
}

// busca em cascatas
int buscarNasMemorias(MMU* mmu, int enderecoGlobal, bool isEscrita, int valorEscrita, RAM* ram) {
    int endBloco = enderecoGlobal / 4;
    int offset = enderecoGlobal % 4;
    mmu->relogioLRU++;
    
    // C1
    int idx = buscarNaCache(mmu->c1, mmu->tamC1, endBloco);
    if(idx != -1) {
        mmu->hitsC1++; mmu->custoTotal += 1;
        mmu->c1[idx].contadorUso = mmu->relogioLRU;
        if(isEscrita) {
            mmu->c1[idx].palavras[offset] = valorEscrita; 
            mmu->c1[idx].atualizado = true; 
        }
        return mmu->c1[idx].palavras[offset];
    }
    mmu->missesC1++;
    
    // C2
    idx = buscarNaCache(mmu->c2, mmu->tamC2, endBloco);
    if(idx != -1) {
        mmu->hitsC2++; mmu->custoTotal += 10;
        mmu->c2[idx].contadorUso = mmu->relogioLRU;
        // CORRIGIDO: Passando ram->tamanhoEmBlocos
        levarParaCache(mmu->c1, mmu->tamC1, &mmu->c2[idx], ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
        if(isEscrita) { 
            mmu->c2[idx].palavras[offset] = valorEscrita; 
            mmu->c2[idx].atualizado = true; 
        }
        return mmu->c2[idx].palavras[offset];
    }
    mmu->missesC2++;
    
    // C3
    idx = buscarNaCache(mmu->c3, mmu->tamC3, endBloco);
    if(idx != -1) {
        mmu->hitsC3++; mmu->custoTotal += 100;
        mmu->c3[idx].contadorUso = mmu->relogioLRU;
        // CORRIGIDO: Passando ram->tamanhoEmBlocos nas chamadas de subida
        levarParaCache(mmu->c2, mmu->tamC2, &mmu->c3[idx], ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
        levarParaCache(mmu->c1, mmu->tamC1, &mmu->c3[idx], ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
        if(isEscrita) { 
            mmu->c3[idx].palavras[offset] = valorEscrita; 
            mmu->c3[idx].atualizado = true; 
        }
        return mmu->c3[idx].palavras[offset];
    }
    mmu->missesC3++;
    
    // --- LOGICA DE RAM E DISCO (TP3) ---
    mmu->acessosRAM++;
    int idxRam = buscarNaCache(ram->blocos, ram->tamanhoEmBlocos, endBloco);
    
    if(idxRam != -1) {
        // RAM HIT
        mmu->hitsRAM++; mmu->custoTotal += 1000;
        ram->blocos[idxRam].contadorUso = mmu->relogioLRU;
    } else {
        // RAM MISS -> VAI PRO DISCO
        mmu->missesRAM++; mmu->acessosDisco++; mmu->custoTotal += 10000; 
        
        // Encontra vaga na RAM usando LRU
        int lruRamIdx = 0;
        bool acheiVagaVazia = false;
        for(int i = 0; i < ram->tamanhoEmBlocos; i++) {
            if(ram->blocos[i].endBloco == -1) {
                lruRamIdx = i;
                acheiVagaVazia = true;
                break;
            }
        }
        
        if(!acheiVagaVazia) {
            unsigned long long menorUsoRam = ram->blocos[0].contadorUso;
            for(int i = 1; i < ram->tamanhoEmBlocos; i++) {
                if(ram->blocos[i].contadorUso < menorUsoRam) {
                    menorUsoRam = ram->blocos[i].contadorUso;
                    lruRamIdx = i;
                }
            }
            // WRITE-BACK RAM -> DISCO
            if(ram->blocos[lruRamIdx].atualizado && ram->blocos[lruRamIdx].endBloco != -1) {
                escreverBlocoNoDisco(ram->blocos[lruRamIdx].endBloco, &ram->blocos[lruRamIdx]);
            }
        }
        
        // Carrega o bloco do disco para a posição selecionada da RAM
        lerBlocoDoDisco(endBloco, &ram->blocos[lruRamIdx]);
        
        // A CORREÇÃO CRÍTICA AQUI:
        ram->blocos[lruRamIdx].endBloco = endBloco; // <-- ADICIONE ESTA LINHA!
        ram->blocos[lruRamIdx].atualizado = false;   // Garante que o bloco novo não vem marcado como modificado
        
        ram->blocos[lruRamIdx].contadorUso = mmu->relogioLRU;
        idxRam = lruRamIdx;
    }
    
    BlocoMemoria* blocoRAM = &ram->blocos[idxRam];
    if(isEscrita) { 
        blocoRAM->palavras[offset] = valorEscrita; 
        blocoRAM->atualizado = true; 
    }
    
    // CORRIGIDO: Passando ram->tamanhoEmBlocos nas três subidas finais da RAM para as Caches
    levarParaCache(mmu->c3, mmu->tamC3, blocoRAM, ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
    levarParaCache(mmu->c2, mmu->tamC2, blocoRAM, ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
    levarParaCache(mmu->c1, mmu->tamC1, blocoRAM, ram->blocos, ram->tamanhoEmBlocos, mmu->relogioLRU);
    if(isEscrita) {
        int idxC3 = buscarNaCache(mmu->c3, mmu->tamC3, endBloco);
        int idxC2 = buscarNaCache(mmu->c2, mmu->tamC2, endBloco);
        int idxC1 = buscarNaCache(mmu->c1, mmu->tamC1, endBloco);
        if(idxC3 != -1) { mmu->c3[idxC3].palavras[offset] = valorEscrita; mmu->c3[idxC3].atualizado = true; }
        if(idxC2 != -1) { mmu->c2[idxC2].palavras[offset] = valorEscrita; mmu->c2[idxC2].atualizado = true; }
        if(idxC1 != -1) { mmu->c1[idxC1].palavras[offset] = valorEscrita; mmu->c1[idxC1].atualizado = true; }
    }
    
    return blocoRAM->palavras[offset];
}

void imprimirEstatisticas(MMU* mmu) {
    int t1 = mmu->hitsC1 + mmu->missesC1;
    int t2 = mmu->hitsC2 + mmu->missesC2;
    int t3 = mmu->hitsC3 + mmu->missesC3;
    int tRam = mmu->hitsRAM + mmu->missesRAM;
    
    double porcC1 = t1 > 0 ? ((double)mmu->hitsC1 / t1) * 100 : 0.0;
    double porcC2 = t2 > 0 ? ((double)mmu->hitsC2 / t2) * 100 : 0.0;
    double porcC3 = t3 > 0 ? ((double)mmu->hitsC3 / t3) * 100 : 0.0;
    double porcRAM = tRam > 0 ? ((double)mmu->hitsRAM / tRam) * 100 : 0.0;
    
    printf("| C1 Hit: %6.2f%% | C2 Hit: %6.2f%% | C3 Hit: %6.2f%% | RAM Hit: %6.2f%% | HD Acc: %4d | Custo: %7d |\n",
           porcC1, porcC2, porcC3, porcRAM, mmu->acessosDisco, mmu->custoTotal);
}