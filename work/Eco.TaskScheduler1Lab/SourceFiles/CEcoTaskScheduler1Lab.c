/*
 * <кодировка символов>
 *   Cyrillic (UTF-8 with signature) - Codepage 65001
 * </кодировка символов>
 *
 * <сводка>
 *   CEcoTaskScheduler1Lab_C761620F
 * </сводка>
 *
 * <описание>
 *   Данный исходный код описывает реализацию интерфейсов CEcoTaskScheduler1Lab_C761620F
 * </описание>
 *
 * <автор>
 *   Copyright (c) 2018 Vladimir Bashev. All rights reserved.
 * </автор>
 *
 */

#include "IEcoSystem1.h"
#include "IEcoInterfaceBus1.h"
#include "IEcoInterfaceBus1MemExt.h"
#include "CEcoTaskScheduler1Lab.h"
#include "CEcoTask1Lab.h"

/* Выделяем память под один экземпляр */
CEcoTaskScheduler1Lab_C761620F g_xCEcoTaskScheduler1Lab_C761620F = {0};

/* Резервируем область под статические задачи */
#define MAX_STATIC_TASK_COUNT   3
CEcoTask1Lab_C761620F g_xCEcoTask1List_C761620F[MAX_STATIC_TASK_COUNT] = {0};

/* Резервируем область под стеки статических задач */
#define MAX_STATIC_STACK_TASK_COUNT   4096 * MAX_STATIC_TASK_COUNT
uint64_t g_xCEcoStackTask1List_C761620F[MAX_STATIC_STACK_TASK_COUNT] = {0};

/* Контекст */
uint64_t * volatile g_pxCurrentTCB_C761620F = 0;

uint64_t g_indx = 0;

#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
/* Только xPack QEMU raspi3b. System Timer C1, периферийный IRQ 1. */
#define C1_REG(address)       (*(volatile uint32_t*)(address))
#define C1_STATUS             C1_REG(0x3F003000u)
#define C1_COUNTER            C1_REG(0x3F003004u)
#define C1_COMPARE            C1_REG(0x3F003010u)
#define C1_BASIC_PENDING      C1_REG(0x3F00B200u)
#define C1_PENDING            C1_REG(0x3F00B204u)
#define C1_ENABLE             C1_REG(0x3F00B210u)
#define C1_DISABLE            C1_REG(0x3F00B21Cu)
#define C1_MASK               (1u << 1)
#define C1_INTERVAL           100000u

/* entry.S возвращает прежний адрес и оставляет IRQ замаскированным. */
typedef void (*TimerIrqHandler_t)(void);
extern TimerIrqHandler_t setTimerIrqAddress(TimerIrqHandler_t pHandler);
static TimerIrqHandler_t g_pPreviousTimerIrq = 0;
static volatile uint32_t g_u32C1Count = 0;
static volatile uint32_t g_u32C1First = 0;
static volatile uint32_t g_u32C1Last = 0;
static volatile uint32_t g_u32C1Source = 0;
static volatile uint32_t g_u32C1Ack = 0;

/* Чтение счётчика для встроенной диагностики */
__attribute__((visibility("hidden"))) uint32_t CEcoTaskScheduler1Lab_C761620F_GetC1Count(void) {
    return g_u32C1Count;
}

/* Срок от текущего CLO. Разность по модулю 2^32 учитывает переход через ноль. */
static __attribute__((target("general-regs-only"))) int16_t CEcoTaskScheduler1Lab_C761620F_ArmC1(void) {
    uint32_t u32Start = 0;
    uint32_t u32Attempt = 0;

    for (u32Attempt = 0; u32Attempt < 2; u32Attempt++) {
        u32Start = C1_COUNTER;
        C1_COMPARE = u32Start + C1_INTERVAL;
        __asm volatile ("dsb sy" ::: "memory");
        if ((C1_COUNTER - u32Start) < C1_INTERVAL || (C1_STATUS & C1_MASK) != 0) {
            return 0;
        }
    }
    return -1;
}

/* Кадр x0-x30 и eret принадлежат irq_handler_stub. Вложенные IRQ не разрешаем. */
static __attribute__((target("general-regs-only"))) void CEcoTaskScheduler1Lab_C761620F_IrqC1(void) {
    uint32_t u32Source = C1_PENDING & C1_MASK;
    uint32_t u32Now = 0;

    __asm volatile ("dsb sy" ::: "memory");
    if (u32Source != 0 && (C1_STATUS & C1_MASK) != 0) {
        u32Now = C1_COUNTER;
        C1_STATUS = C1_MASK;
        __asm volatile ("dsb sy" ::: "memory");
        g_u32C1Ack = ((C1_STATUS & C1_MASK) == 0);
        g_u32C1Source = u32Source;
        if (g_u32C1Count == 0) {
            g_u32C1First = u32Now;
        }
        g_u32C1Last = u32Now;
        g_u32C1Count++;
        if (g_u32C1Ack == 0 || CEcoTaskScheduler1Lab_C761620F_ArmC1() != 0) {
            C1_DISABLE = C1_MASK;
        }
        __asm volatile ("dsb sy" ::: "memory");
    }
    else if ((C1_BASIC_PENDING & 1u) != 0 && g_pPreviousTimerIrq != 0) {
        /* Только исходный ARM Timer. В данной модели он не генерирует IRQ. */
        g_pPreviousTimerIrq();
    }
}

/* Диагностика одного запуска. Слот 3 обозначает стек Start. */
enum { LOW, TOP, DONE, ARRIVAL, BURST, USED, SERVICE_US, RUN_FIELDS };
enum { FROM, TO, PC, SP_VALUE, NEXT_PC, NEXT_SP, IRQ_NUMBER, FINISHED, TICK, LEFT_A, LEFT_B, LEFT_C, TRACE_FIELDS };
#define ROOT_SLOT 3u
#define TRACE_SIZE 64u
#define IRQ_CODE __attribute__((target("general-regs-only")))
#define LOCAL_DATA __attribute__((visibility("hidden")))
LOCAL_DATA volatile uint64_t g_xRun[3][RUN_FIELDS];
LOCAL_DATA volatile uint64_t g_xTrace[TRACE_SIZE][TRACE_FIELDS];
LOCAL_DATA volatile uint32_t g_u32Events;
LOCAL_DATA volatile uint32_t g_u32Fault;
LOCAL_DATA volatile uint32_t g_u32SliceStart;
static volatile uint32_t g_u32Active;
static volatile uint32_t g_u32ExitedAt[3];
static uint64_t* g_pRoot;
/* Строка сценария привязана к функции, независимо от порядка NewTask. */
LOCAL_DATA void (*g_pJobEntry[3])(void);
static uint32_t g_u32Slot[3];
/* Накопленные кванты и микросекунды на границах интервалов C1. */
LOCAL_DATA volatile uint64_t g_xAccount[TRACE_SIZE][3][2];
/* Независимые внешние границы каждого интервала, включая вход и выход. */
LOCAL_DATA volatile uint32_t g_u32Window[TRACE_SIZE][2];
static uint32_t g_u32Previous;
#define SLOT(i) g_xCEcoTask1List_C761620F[g_u32Slot[i]]
#define STACK(i) (&g_xCEcoStackTask1List_C761620F[(i) * 4096])
#define GUARD(i,n) (0xC1760000u + (i) * 16u + (n))

IRQ_CODE void CEcoTaskScheduler1Lab_C761620F_TaskSwitchContext(void);
extern void EcoContextC1(void);

/* Вход непосредственно из irq_handler_stub. SP указывает на кадр x0-x30. */
__asm__(
    ".text\n.balign 4\n.type EcoContextC1, %function\nEcoContextC1:\n"
    "sub sp, sp, #0x230\n"
    "mrs x0, elr_el1\nmrs x1, spsr_el1\nstp x0, x1, [sp]\n"
    "mrs x0, fpcr\nmrs x1, fpsr\nstp x0, x1, [sp, #16]\n"
    "str x30, [sp, #32]\n"
    "stp q0, q1, [sp, #48]\n"
    "stp q2, q3, [sp, #80]\n"
    "stp q4, q5, [sp, #112]\n"
    "stp q6, q7, [sp, #144]\n"
    "stp q8, q9, [sp, #176]\n"
    "stp q10, q11, [sp, #208]\n"
    "stp q12, q13, [sp, #240]\n"
    "stp q14, q15, [sp, #272]\n"
    "stp q16, q17, [sp, #304]\n"
    "stp q18, q19, [sp, #336]\n"
    "stp q20, q21, [sp, #368]\n"
    "stp q22, q23, [sp, #400]\n"
    "stp q24, q25, [sp, #432]\n"
    "stp q26, q27, [sp, #464]\n"
    "stp q28, q29, [sp, #496]\n"
    "stp q30, q31, [sp, #528]\n"
    "mov x0, sp\nbl EcoDispatchC1\n"
    "ldr x30, [sp, #32]\nmov sp, x0\n"
    "ldp q0, q1, [sp, #48]\n"
    "ldp q2, q3, [sp, #80]\n"
    "ldp q4, q5, [sp, #112]\n"
    "ldp q6, q7, [sp, #144]\n"
    "ldp q8, q9, [sp, #176]\n"
    "ldp q10, q11, [sp, #208]\n"
    "ldp q12, q13, [sp, #240]\n"
    "ldp q14, q15, [sp, #272]\n"
    "ldp q16, q17, [sp, #304]\n"
    "ldp q18, q19, [sp, #336]\n"
    "ldp q20, q21, [sp, #368]\n"
    "ldp q22, q23, [sp, #400]\n"
    "ldp q24, q25, [sp, #432]\n"
    "ldp q26, q27, [sp, #464]\n"
    "ldp q28, q29, [sp, #496]\n"
    "ldp q30, q31, [sp, #528]\n"
    "ldp x0, x1, [sp, #16]\nmsr fpcr, x0\nmsr fpsr, x1\n"
    "ldp x0, x1, [sp]\nmsr elr_el1, x0\nmsr spsr_el1, x1\n"
    "clrex\nadd sp, sp, #0x230\nret\n.size EcoContextC1, .-EcoContextC1\n");

/* Адрес возврата функции задачи. Передача управления только по IRQ. */
static __attribute__((noreturn)) void TaskExit(void) {
    __asm volatile ("msr daifset, #2" ::: "memory");
    g_u32ExitedAt[g_indx] = C1_COUNTER;
    if (g_u32Events && g_u32Events <= TRACE_SIZE) {
        g_u32Window[g_u32Events-1][1] = C1_COUNTER;
    }
    g_xRun[g_indx][DONE] = 1;
    __asm volatile ("msr daifclr, #2" ::: "memory");
    for (;;) {
        __asm volatile ("wfi" ::: "memory");
    }
}

static IRQ_CODE int16_t ValidStack(uint32_t i, uint64_t* pFrame) {
    uint32_t n = 0;
    uint64_t address = (uint64_t)pFrame;

    if ((address & 15u) || address < g_xRun[i][LOW] + 1024 ||
        address > g_xRun[i][TOP] - 0x330 || (pFrame[1] & 0x9fu) != 5 ||
        !pFrame[0] || (pFrame[0] & 3u)) {
        return 0;
    }
    for (n = 0; n < 8; ++n) {
        if (STACK(i)[n] != GUARD(i,n)) {
            return 0;
        }
    }
    return 1;
}

/* Кадр K, затем штатный кадр G. */
static int16_t PrepareTasks(void) {
    uint32_t i = 0;
    uint32_t n = 0;
    uint64_t* pFrame = 0;
    uint32_t slots = 0;
    uint64_t end = 0;

    g_u32Events = 0;
    g_u32Fault = 0;
    for (i = 0; i < MAX_STATIC_TASK_COUNT; ++i) {
        if (!g_pJobEntry[i] || !g_xRun[i][BURST] || g_xRun[i][BURST] >= TRACE_SIZE ||
            g_xRun[i][ARRIVAL] >= TRACE_SIZE) {
            return -1;
        }
        for (n = 0; n < MAX_STATIC_TASK_COUNT; ++n) {
            if (g_xCEcoTask1List_C761620F[n].pfunc == g_pJobEntry[i]) {
                break;
            }
        }
        if (n == MAX_STATIC_TASK_COUNT || (slots & (1u << n))) {
            return -1;
        }
        slots |= 1u << n;
        g_u32Slot[i] = n;
    }
    for (i = 0; i < MAX_STATIC_TASK_COUNT; ++i) {
        /* После каждого поступления должен помещаться весь оставшийся
           поток новых задач и запись последнего возврата в Start. */
        end = g_xRun[i][ARRIVAL];
        for (n = 0; n < MAX_STATIC_TASK_COUNT; ++n) {
            if (g_xRun[n][ARRIVAL] >= g_xRun[i][ARRIVAL]) {
                end += g_xRun[n][BURST];
            }
        }
        if (end >= TRACE_SIZE) {
            return -1;
        }
    }
    for (i = 0; i < MAX_STATIC_TASK_COUNT; ++i) {
        g_xRun[i][LOW] = (uint64_t)STACK(i);
        g_xRun[i][TOP] = (uint64_t)STACK(i + 1) & ~15ul;
        g_xRun[i][DONE] = 0;
        g_xRun[i][USED] = 0;
        g_xRun[i][SERVICE_US] = 0;
        for (n = 0; n < 8; ++n) {
            STACK(i)[n] = GUARD(i,n);
        }
        pFrame = (uint64_t*)(g_xRun[i][TOP] - 0x330);
        for (n = 0; n < 0x330 / 8; ++n) {
            pFrame[n] = 0;
        }
        pFrame[0] = (uint64_t)SLOT(i).pfunc;
        pFrame[1] = 0x345u; /* EL1h, IRQ разрешены */
        pFrame[0x328 / 8] = (uint64_t)TaskExit;
        SLOT(i).m_sp = (byte_t*)pFrame;
    }
    g_indx = ROOT_SLOT;
    g_pxCurrentTCB_C761620F = 0;
    return 0;
}

static IRQ_CODE __attribute__((used,noinline,noclone)) uint64_t* EcoDispatchC1(uint64_t* pFrame) {
    uint32_t count = g_u32C1Count;
    uint32_t i = g_indx;
    uint32_t n = g_u32Events;
    uint64_t* pNext = 0;

    CEcoTaskScheduler1Lab_C761620F_IrqC1();
    if (!g_u32Active || count == g_u32C1Count) {
        return pFrame;
    }
    if (i == ROOT_SLOT) {
        g_pRoot = pFrame;
    }
    else {
        /* Один квант за фактическое владение CPU между двумя IRQ C1. */
        if (!g_xRun[i][DONE] && n && n <= TRACE_SIZE) {
            g_u32Window[n-1][1] = C1_COUNTER;
        }
        ++g_xRun[i][USED];
        g_xRun[i][SERVICE_US] += (uint32_t)((g_xRun[i][DONE] ? g_u32ExitedAt[i] :
            g_u32C1Last) - g_u32SliceStart);
        if (!g_xRun[i][DONE] && g_xRun[i][USED] >= g_xRun[i][BURST]) {
            g_u32Fault = 5;
        }
        SLOT(i).m_sp = (byte_t*)pFrame;
        if (!ValidStack(i, pFrame)) {
            g_u32Fault = 1;
        }
    }
    if (!g_u32C1Ack || !(C1_ENABLE & C1_MASK) || n >= TRACE_SIZE) {
        g_u32Fault = 2;
    }
    g_u32Previous = i;
    if (!g_u32Fault) {
        CEcoTaskScheduler1Lab_C761620F_TaskSwitchContext();
    }
    if (g_indx != ROOT_SLOT && !ValidStack(g_indx, (uint64_t*)SLOT(g_indx).m_sp)) {
        g_u32Fault = 3;
    }
    if (g_u32Fault) {
        g_indx = ROOT_SLOT;
    }
    if (g_indx == ROOT_SLOT) {
        /* В простое возвращаемся в Start до ближайшего поступления. */
        g_u32Active = !g_u32Fault && !(g_xRun[0][DONE] && g_xRun[1][DONE] && g_xRun[2][DONE]);
        pNext = g_pRoot;
        g_pxCurrentTCB_C761620F = 0;
    }
    else {
        g_pxCurrentTCB_C761620F = (uint64_t*)&SLOT(g_indx);
        pNext = (uint64_t*)SLOT(g_indx).m_sp;
    }
    if (n < TRACE_SIZE) {
        g_xTrace[n][FROM] = i;
        g_xTrace[n][TO] = g_indx;
        g_xTrace[n][PC] = pFrame[0];
        g_xTrace[n][SP_VALUE] = (uint64_t)pFrame + 0x330;
        g_xTrace[n][NEXT_PC] = pNext[0];
        g_xTrace[n][NEXT_SP] = (uint64_t)pNext + 0x330;
        g_xTrace[n][IRQ_NUMBER] = g_u32C1Count;
        g_xTrace[n][FINISHED] = i != ROOT_SLOT && g_xRun[i][DONE];
        g_xTrace[n][TICK] = n;
        g_xTrace[n][LEFT_A] = g_xRun[0][DONE] ? 0 : g_xRun[0][BURST] - g_xRun[0][USED];
        g_xTrace[n][LEFT_B] = g_xRun[1][DONE] ? 0 : g_xRun[1][BURST] - g_xRun[1][USED];
        g_xTrace[n][LEFT_C] = g_xRun[2][DONE] ? 0 : g_xRun[2][BURST] - g_xRun[2][USED];
        for (i = 0; i < MAX_STATIC_TASK_COUNT; ++i) {
            g_xAccount[n][i][0] = g_xRun[i][USED];
            g_xAccount[n][i][1] = g_xRun[i][SERVICE_US];
        }
        g_u32Events = n + 1;
        g_u32Window[n][0] = C1_COUNTER;
    }
    g_u32SliceStart = C1_COUNTER;
    return pNext;
}

static void CEcoTaskScheduler1Lab_C761620F_StartC1(void) {
    uint64_t u64Daif = 0;

    /* Не занимать уже настроенный канал. Маршрут GPU IRQ на CPU0 оставляем штатным. */
    if ((C1_ENABLE & C1_MASK) != 0 || C1_COMPARE != 0 || (C1_STATUS & C1_MASK) != 0) {
        return;
    }
    __asm volatile ("mrs %0, daif" : "=r"(u64Daif) :: "memory");
    g_pPreviousTimerIrq = setTimerIrqAddress(EcoContextC1);
    if (CEcoTaskScheduler1Lab_C761620F_ArmC1() == 0) {
        C1_ENABLE = C1_MASK;
    }
    else {
        setTimerIrqAddress(g_pPreviousTimerIrq);
    }
    __asm volatile ("dsb sy\n\tmsr daif, %0\n\tisb" :: "r"(u64Daif) : "memory");
}
#endif

/*
 *
 * <сводка>
 *   Функция TaskSwitchContext
 * </сводка>
 *
 * <описание>
 *   Функция 
 * </описание>
 *
 */

#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
IRQ_CODE void CEcoTaskScheduler1Lab_C761620F_TaskSwitchContext(void) {
    uint32_t i = 0;
    uint32_t best = ROOT_SLOT;
    uint64_t shortest = 0;
    uint64_t left = 0;

    /* SRTF. При равенстве сохраняем текущую задачу, затем порядок поступления и слота. */
    for (i = 0; i < MAX_STATIC_TASK_COUNT; ++i) {
        if (g_xRun[i][DONE] || g_xRun[i][ARRIVAL] > g_u32Events) {
            continue;
        }
        left = g_xRun[i][BURST] - g_xRun[i][USED];
        if (best == ROOT_SLOT || left < shortest ||
            (left == shortest && (i == g_u32Previous ||
             (best != g_u32Previous && g_xRun[i][ARRIVAL] < g_xRun[best][ARRIVAL])))) {
            best = i;
            shortest = left;
        }
    }
    g_indx = best;
}
#else
/*__attribute__((naked))*/ void CEcoTaskScheduler1Lab_C761620F_TaskSwitchContext( void ) {

        //if (g_pxCurrentTCB_C761620F == (uint64_t*)&g_xCEcoTask1List_C761620F[g_indx] && g_xCEcoTask1List_C761620F[g_indx].pfunc != 0) {
            g_indx++;
            if (g_indx > 1) {
                g_indx = 0;
            }

          //  g_pxCurrentTCB_C761620F = (uint64_t*)&g_xCEcoTask1List_C761620F[g_indx];
        //}

   // g_xCEcoTaskScheduler1Lab_C761620F.m_pIArmTimer->pVTbl->Reset(g_xCEcoTaskScheduler1Lab_C761620F.m_pIArmTimer);
    g_xCEcoTask1List_C761620F[g_indx].pfunc();
}
#endif

/*
 *
 * <сводка>
 *   Функция TimerHandler
 * </сводка>
 *
 * <описание>
 *   Функция 
 * </описание>
 *
 */
void CEcoTaskScheduler1Lab_C761620F_TimerHandler(void) {

    /* Сохранение контекста текущей задачи */
    //__asm volatile (
    //"STP 	X0, X1, [SP, #-0x10]! \n"
    //"STP 	X2, X3, [SP, #-0x10]! \n"
    //"STP 	X4, X5, [SP, #-0x10]! \n"
    //"STP 	X6, X7, [SP, #-0x10]! \n"
    //"STP 	X8, X9, [SP, #-0x10]! \n"
    //"STP 	X10, X11, [SP, #-0x10]!\n"
    //"STP 	X12, X13, [SP, #-0x10]!\n"
    //"STP 	X14, X15, [SP, #-0x10]!\n"
    //"STP 	X16, X17, [SP, #-0x10]!\n"
    //"STP 	X18, X19, [SP, #-0x10]!\n"
    //"STP 	X20, X21, [SP, #-0x10]!\n"
    //"STP 	X22, X23, [SP, #-0x10]!\n"
    //"STP 	X24, X25, [SP, #-0x10]!\n"
    //"STP 	X26, X27, [SP, #-0x10]!\n"
    //"STP 	X28, X29, [SP, #-0x10]!\n"
    //"STP 	X30, XZR, [SP, #-0x10]!\n"
    //"MRS		X3, SPSR_EL1\n"
    //"MRS		X2, ELR_EL1\n"
    //"STP 	X2, X3, [SP, #-0x10]!\n"
    //"LDR 	X0, =g_pxCurrentTCB_C761620F \n"
    //"LDR 	X1, [X0] \n"
    //"MOV 	X0, SP \n"
    //"STR 	X0, [X1] \n"
    //);
    /* Переключение контекста задач */
    __asm volatile (
    "BL 	CEcoTaskScheduler1Lab_C761620F_TaskSwitchContext \n"
    );

    /* Востановление контекста следующей задачи */
    //__asm volatile ( "LDR		X0, =g_pxCurrentTCB_C761620F \n"
    //"LDR		X1, [X0] \n"
    //"LDR		X0, [X1] \n"
    //"MOV		SP, X0 \n"
    //"LDP 	X2, X3, [SP], #0x10 \n"
    //"MSR		SPSR_EL1, X3 \n"
    //"MSR		ELR_EL1, X2 \n"
    //"LDP 	X30, XZR, [SP], #0x10 \n"
    //"LDP 	X28, X29, [SP], #0x10 \n"
    //"LDP 	X26, X27, [SP], #0x10 \n"
    //"LDP 	X24, X25, [SP], #0x10 \n"
    //"LDP 	X22, X23, [SP], #0x10 \n"
    //"LDP 	X20, X21, [SP], #0x10 \n"
    //"LDP 	X18, X19, [SP], #0x10 \n"
    //"LDP 	X16, X17, [SP], #0x10 \n"
    //"LDP 	X14, X15, [SP], #0x10 \n"
    //"LDP 	X12, X13, [SP], #0x10 \n"
    //"LDP 	X10, X11, [SP], #0x10 \n"
    //"LDP 	X8, X9, [SP], #0x10 \n"
    //"LDP 	X6, X7, [SP], #0x10 \n"
    //"LDP 	X4, X5, [SP], #0x10 \n"
    //"LDP 	X2, X3, [SP], #0x10 \n"
    //"LDP 	X0, X1, [SP], #0x10 \n"
    //"ERET \n"
    //);
    
}


/*
 *
 * <сводка>
 *   Функция QueryInterface
 * </сводка>
 *
 * <описание>
 *   Функция QueryInterface для интерфейса IEcoTaskScheduler1Lab
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_QueryInterface(/* in */ IEcoTaskScheduler1Ptr_t me, /* in */ const UGUID* riid, /* out */ void** ppv) {
    CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;

    /* Проверка указателей */
    if (me == 0 || ppv == 0) {
        return ERR_ECO_POINTER;
    }

    /* Проверка и получение запрошенного интерфейса */
    if ( IsEqualUGUID(riid, &IID_IEcoTaskScheduler1) ) {
        *ppv = &pCMe->m_pVTblIScheduler;
        pCMe->m_pVTblIScheduler->AddRef((IEcoTaskScheduler1*)pCMe);
    }
    else if ( IsEqualUGUID(riid, &IID_IEcoUnknown) ) {
        *ppv = &pCMe->m_pVTblIScheduler;
        pCMe->m_pVTblIScheduler->AddRef((IEcoTaskScheduler1*)pCMe);
    }
    else {
        *ppv = 0;
        return ERR_ECO_NOINTERFACE;
    }
    return ERR_ECO_SUCCESS;
}

/*
 *
 * <сводка>
 *   Функция AddRef
 * </сводка>
 *
 * <описание>
 *   Функция AddRef для интерфейса IEcoTaskScheduler1Lab
 * </описание>
 *
 */
static uint32_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_AddRef(/* in */ IEcoTaskScheduler1Ptr_t me) {
    CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;

    /* Проверка указателя */
    if (me == 0 ) {
        return -1;
    }

    return atomicincrement_int32_t(&pCMe->m_cRef);
}

/*
 *
 * <сводка>
 *   Функция Release
 * </сводка>
 *
 * <описание>
 *   Функция Release для интерфейса IEcoTaskScheduler1Lab
 * </описание>
 *
 */
static uint32_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_Release(/* in */ IEcoTaskScheduler1Ptr_t me) {
    CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;

    /* Проверка указателя */
    if (me == 0 ) {
        return -1;
    }

    /* Уменьшение счетчика ссылок на компонент */
    atomicdecrement_int32_t(&pCMe->m_cRef);

    /* В случае обнуления счетчика, освобождение данных экземпляра */
    if ( pCMe->m_cRef == 0 ) {
        deleteCEcoTaskScheduler1Lab_C761620F((IEcoTaskScheduler1*)pCMe);
        return 0;
    }
    return pCMe->m_cRef;
}

/*
 *
 * <сводка>
 *   Функция Init
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_Init(/*in*/IEcoTaskScheduler1Ptr_t me, /*in*/ IEcoInterfaceBus1Ptr_t pIBus) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 || pIBus == 0) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция InitWith
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_InitWith(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ IEcoInterfaceBus1Ptr_t pIBus, /*in*/ voidptr_t heapStartAddress, /*in*/ uint32_t size) {
    CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;
    int16_t result = -1;

    /* Проверка указателей */
    if (me == 0 || pIBus == 0) {
        return -1;
    }

    /* Инициализация данных */
    pCMe->m_pTaskList = g_xCEcoTask1List_C761620F;
    pCMe->m_pIBus = pIBus;

    /* Получение интерфейса для работы с программируемым таймером */
    result = pCMe->m_pIBus->pVTbl->QueryComponent(pCMe->m_pIBus, &CID_EcoTimer1, 0, &IID_IEcoTimer1, (void**) &pCMe->m_pIArmTimer);
    /* Проверка */
    if (result != 0 || pCMe->m_pIArmTimer == 0) {
        return result;
    }

    /* Установка обработчика прерывания программируемого таймера */
    pCMe->m_pIArmTimer->pVTbl->set_Interval(pCMe->m_pIArmTimer, 1000000);
    pCMe->m_pIArmTimer->pVTbl->set_IrqHandler(pCMe->m_pIArmTimer, (voidptr_t*)CEcoTaskScheduler1Lab_C761620F_TimerHandler);

    return 0;
}

/*
 *
 * <сводка>
 *   Функция NewTask
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_NewTask(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ voidptr_t address, /*in*/ voidptr_t data, /*in*/ uint32_t stackSize, /* out */ IEcoTask1** ppITask) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/
    int32_t indx = 0;
    int32_t reg = 30;
    uint64_t* pxTopOfStack = 0;

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    /* Проверяем указатель пула статических задач */
    for (indx = 0; indx < 3; indx++) {
        if (g_xCEcoTask1List_C761620F[indx].pfunc == 0) {
            g_xCEcoTask1List_C761620F[indx].pfunc = address;
            g_xCEcoTask1List_C761620F[indx].m_cRef = 1;
//            g_xCEcoTask1List_C761620F[indx].m_sp = (byte_t*)&g_xCEcoStackTask1List_C761620F[indx*4096];
            g_xCEcoTask1List_C761620F[indx].m_sp = (byte_t*)((uint64_t)&g_xCEcoStackTask1List_C761620F[(indx + 1)*4096] & ~15ul);
            pxTopOfStack = g_xCEcoTask1List_C761620F[indx].m_sp;
            while (reg > 0) {
                pxTopOfStack--;
                reg--;
            }
            *pxTopOfStack = (uint64_t)g_xCEcoTask1List_C761620F[indx].pfunc;
            *ppITask = (IEcoTask1*)&g_xCEcoTask1List_C761620F[indx];
            return 0;
            break;
        }
    }
    return -1;
}

/*
 *
 * <сводка>
 *   Функция DeleteTask
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_DeleteTask(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ uint16_t taskId) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция SuspendTask
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_SuspendTask(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ uint16_t taskId) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция ResumeTask
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_ResumeTask(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ uint16_t taskId) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция RegisterInterrupt
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_RegisterInterrupt(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ uint16_t number, /*in*/ voidptr_t handlerAddress, /*in*/ int32_t flag) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция UnRegisterInterrupt
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_UnRegisterInterrupt(/*in*/ IEcoTaskScheduler1Ptr_t me, /*in*/ uint16_t number) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция Start
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_Start(/*in*/ IEcoTaskScheduler1Ptr_t me) {
    CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    /* Запускаем таймер */
    //pCMe->m_pIArmTimer->pVTbl->Start(pCMe->m_pIArmTimer);
#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
    {
        uint64_t mask = 0;
        uint32_t start = C1_COUNTER;

        __asm volatile ("mrs %0, daif\nmsr daifset, #2" : "=r"(mask) :: "memory");
        if (pCMe->m_pTaskList == 0 || PrepareTasks() != 0) {
            __asm volatile ("msr daif, %0" :: "r"(mask) : "memory");
            return -1;
        }
        if (!g_u32C1Count) {
            CEcoTaskScheduler1Lab_C761620F_StartC1();
        }
        if (!(C1_ENABLE & C1_MASK)) {
            __asm volatile ("msr daif, %0" :: "r"(mask) : "memory");
            return -1;
        }
        g_u32Active = 1;
        __asm volatile ("msr daifclr, #2\nisb" ::: "memory");
        while (g_u32Active && C1_COUNTER - start < 8000000u) {
            __asm volatile ("nop" ::: "memory");
        }
        __asm volatile ("msr daifset, #2" ::: "memory");
        if (g_u32Active) {
            g_u32Fault = 4;
            g_u32Active = 0;
        }
        __asm volatile ("msr daif, %0" :: "r"(mask) : "memory");
        return g_u32Fault ? -1 : 0;
    }
#else
    g_pxCurrentTCB_C761620F = (uint64_t*)&pCMe->m_pTaskList[0];


    /* Передаем управление задаче */
    while (1) {
        if (g_pxCurrentTCB_C761620F == (uint64_t*)&pCMe->m_pTaskList[g_indx] && pCMe->m_pTaskList[g_indx].pfunc != 0) {
            pCMe->m_pTaskList[g_indx].pfunc();
            g_indx++;
            if (g_indx >= MAX_STATIC_TASK_COUNT) {
                g_indx = 0;
            }
            else if (pCMe->m_pTaskList[g_indx].pfunc == 0) {
                g_indx = 0;
            }
            g_pxCurrentTCB_C761620F = (uint64_t*)&pCMe->m_pTaskList[g_indx];
        }
        else {
            asm volatile ("NOP\n\t" ::: "memory");
        }
    }
    return 0;
#endif
}

/*
 *
 * <сводка>
 *   Функция Stop
 * </сводка>
 *
 * <описание>
 *   Функция
 * </описание>
 *
 */
static int16_t ECOCALLMETHOD CEcoTaskScheduler1Lab_C761620F_Stop(/*in*/ struct IEcoTaskScheduler1* me) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/*
 *
 * <сводка>
 *   Функция Init
 * </сводка>
 *
 * <описание>
 *   Функция инициализации экземпляра
 * </описание>
 *
 */
int16_t ECOCALLMETHOD initCEcoTaskScheduler1Lab_C761620F(/*in*/ IEcoTaskScheduler1Ptr_t me, /* in */ struct IEcoUnknown *pIUnkSystem) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)me;*/

    /* Проверка указателей */
    if (me == 0 ) {
        return -1;
    }

    return 0;
}

/* Create Virtual Table IEcoTaskScheduler1Lab */
IEcoTaskScheduler1VTbl g_x155C975395654F85B9AA27D5F377A79EVTbl_C761620F = {
    CEcoTaskScheduler1Lab_C761620F_QueryInterface,
    CEcoTaskScheduler1Lab_C761620F_AddRef,
    CEcoTaskScheduler1Lab_C761620F_Release,
    CEcoTaskScheduler1Lab_C761620F_Init,
    CEcoTaskScheduler1Lab_C761620F_InitWith,
    CEcoTaskScheduler1Lab_C761620F_NewTask,
    CEcoTaskScheduler1Lab_C761620F_DeleteTask,
    CEcoTaskScheduler1Lab_C761620F_SuspendTask,
    CEcoTaskScheduler1Lab_C761620F_ResumeTask,
    CEcoTaskScheduler1Lab_C761620F_RegisterInterrupt,
    CEcoTaskScheduler1Lab_C761620F_UnRegisterInterrupt,
    CEcoTaskScheduler1Lab_C761620F_Start,
    CEcoTaskScheduler1Lab_C761620F_Stop
};

/*
 *
 * <сводка>
 *   Функция Create
 * </сводка>
 *
 * <описание>
 *   Функция создания экземпляра
 * </описание>
 *
 */
int16_t ECOCALLMETHOD createCEcoTaskScheduler1Lab_C761620F(/* in */ IEcoUnknown* pIUnkSystem, /* in */ IEcoUnknown* pIUnkOuter, /* out */ IEcoTaskScheduler1Ptr_t* ppITaskScheduler) {
    int16_t result = -1;
    CEcoTaskScheduler1Lab_C761620F* pCMe = 0;

    /* Проверка указателей */
    if (ppITaskScheduler == 0) {
        return result;
    }

    /* Получение указателя на структуру компонента расположенной в области инициализированных данных */
    pCMe = &g_xCEcoTaskScheduler1Lab_C761620F;

    if (pCMe->m_cRef == 0) {
        /* Установка счетчика ссылок на компонент */
        pCMe->m_cRef = 1;

        /* Создание таблицы функций интерфейса IEcoTaskScheduler1 */
        pCMe->m_pVTblIScheduler = &g_x155C975395654F85B9AA27D5F377A79EVTbl_C761620F;

        result = 0;
    }

    /* Возврат указателя на интерфейс */
    *ppITaskScheduler = (IEcoTaskScheduler1*)pCMe;

    return result;
}

/*
 *
 * <сводка>
 *   Функция Delete
 * </сводка>
 *
 * <описание>
 *   Функция освобождения экземпляра
 * </описание>
 *
 */
void ECOCALLMETHOD deleteCEcoTaskScheduler1Lab_C761620F(/* in */ IEcoTaskScheduler1Ptr_t pITaskScheduler) {
    /*CEcoTaskScheduler1Lab_C761620F* pCMe = (CEcoTaskScheduler1Lab_C761620F*)pITaskScheduler;*/

}
