#include "../include/cpu.h"
#include <stdio.h>
#include <stdlib.h> 
#include <stdbool.h>

void carregarPrograma(CPU *cpu, Instrucao *programa, int tamanho){
    cpu->programa = programa;
    cpu->tamanhoPrograma = tamanho;
}

// Função auxiliar interna para executar rotinas (Programa Principal ou Tratador)
static void rodarCicloCPU(CPU *cpu, RAM *ram, MMU *mmu, bool permitirInterrupcao) {
    while(cpu->opcode != -1 && cpu->pc < cpu->tamanhoPrograma){
        Instrucao atual = cpu->programa[cpu->pc];

        cpu->opcode = atual.opcode;
        switch(cpu->opcode){
            case -1:
                printf("\n[HALT]\n");
                return; // Encerra a execução desta rotina

            case 0: // SUM
                cpu->registrador1 = buscarNasMemorias(mmu, atual.add1, false, 0, ram);
                cpu->registrador2 = buscarNasMemorias(mmu, atual.add2, false, 0, ram);
                cpu->registrador1 += cpu->registrador2;
                buscarNasMemorias(mmu, atual.add3, true, cpu->registrador1, ram);

                printf("\n[SUM]");
                printf("\nRAM[%d] + RAM[%d] -> RAM[%d]\n", atual.add1, atual.add2, atual.add3);
                break;

            case 1: // SUB
                cpu->registrador1 = buscarNasMemorias(mmu, atual.add1, false, 0, ram);
                cpu->registrador2 = buscarNasMemorias(mmu, atual.add2, false, 0, ram);
                cpu->registrador1 -= cpu->registrador2;
                buscarNasMemorias(mmu, atual.add3, true, cpu->registrador1, ram);

                printf("\n[SUB]");
                printf("\nRAM[%d] - RAM[%d] -> RAM[%d]\n", atual.add1, atual.add2, atual.add3);
                break;

            case 2: // MOV REG -> RAM
                if(atual.add1 == 1){
                    buscarNasMemorias(mmu, atual.add2, true, cpu->registrador1, ram);
                } else {
                    buscarNasMemorias(mmu, atual.add2, true, cpu->registrador2, ram);
                }
                printf("\n[MOV REG -> RAM]\n");
                break;

            case 3: // MOV RAM -> REG
                if(atual.add1 == 1){
                    cpu->registrador1 = buscarNasMemorias(mmu, atual.add2, false, 0, ram);
                } else {
                    cpu->registrador2 = buscarNasMemorias(mmu, atual.add2, false, 0, ram);
                }
                printf("\n[MOV RAM -> REG]\n");
                break;

            case 4: // LOAD
                if(atual.add1 == 1){
                    cpu->registrador1 = atual.add2;
                } else {
                    cpu->registrador2 = atual.add2;
                }
                printf("\n[LOAD]\n");
                break;

            case 5: // COPY (Mantido o comportamento original de escrita no operando)
                if(atual.add1 == 1){
                    cpu->programa[cpu->pc].add2 = cpu->registrador1;
                } else {
                    cpu->programa[cpu->pc].add2 = cpu->registrador2;
                }
                printf("\n[COPY]\n");
                break;

            default:
                printf("\nOpcode invalido (%d).\n", cpu->opcode);
                break;
        }
        
        cpu->pc++;

        // Verifica interrupção (Apenas se não for HALT e se houver tratador configurado)
        // Verifica interrupção
        if (permitirInterrupcao && cpu->opcode != -1 && cpu->programaTratador != NULL && cpu->tamanhoTratador > 0) {
            int probabilidade = rand() % 100;

            if(probabilidade < 10) {
                printf("\n>>> [INTERRUPÇÃO DETECTADA] <<<\n");
                // 1. Salva o contexto do programa principal
                int pcAnterior = cpu->pc;
                int opcodeAnterior = cpu->opcode;

                int registrador1Anterior = cpu->registrador1;
                int registrador2Anterior = cpu->registrador2;

                Instrucao *programaAnterior = cpu->programa;
                int tamanhoAnterior = cpu->tamanhoPrograma;

                // 2. Configura o tratador
                cpu->programa = cpu->programaTratador;
                cpu->tamanhoPrograma = cpu->tamanhoTratador;

                cpu->pc = 0;
                cpu->opcode = 0;

                printf("-> Executando o Tratador de Interrupcao...\n");

                // 3. Executa sem permitir outra interrupção
                rodarCicloCPU(cpu, ram, mmu, false);

                // 4. Restaura todo o contexto
                cpu->programa = programaAnterior;
                cpu->tamanhoPrograma = tamanhoAnterior;

                cpu->pc = pcAnterior;
                cpu->opcode = opcodeAnterior;

                cpu->registrador1 = registrador1Anterior;
                cpu->registrador2 = registrador2Anterior;

                printf(">>> [FIM DA INTERRUPÇÃO] - Retornando ao programa principal <<<\n\n");
            }
        }
    }
}

void executarCPU(CPU *cpu, RAM *ram, MMU *mmu) {
    cpu->opcode = 0;
    cpu->pc = 0;
    rodarCicloCPU(cpu, ram, mmu, true);
}