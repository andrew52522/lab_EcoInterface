/*
 * <кодировка символов>
 *   Cyrillic (UTF-8 with signature) - Codepage 65001
 * </кодировка символов>
 *
 * <сводка>
 *   EcoVFB1
 * </сводка>
 *
 * <описание>
 *   Данный исходный файл является точкой входа
 * </описание>
 *
 * <автор>
 *   Copyright (c) 2018 Vladimir Bashev. All rights reserved.
 * </автор>
 *
 */


/* Eco OS */
#include "IEcoSystem1.h"
#include "IdEcoMemoryManager1.h"
#include "IdEcoMemoryManager1Lab.h"
#include "IEcoVirtualMemory1.h"
#include "IEcoTaskScheduler1.h"
#include "IdEcoTaskScheduler1Lab.h"
#include "IdEcoTimer1.h"
#include "IEcoSystemTimer1.h"
#include "IdEcoInterfaceBus1.h"
#include "IdEcoFileSystemManagement1.h"
#include "IEcoInterfaceBus1MemExt.h"
#include "IdEcoIPCCMailbox1.h"
#include "IdEcoVFB1.h"
#include "IEcoVBIOS1Video.h"
#include "IdEcoMutex1Lab.h"
#include "IdEcoSemaphore1Lab.h"
#include "DefEcoIPCCMailbox1BCM283x.h"
#include "ErrEcoCodes.h"

/* Начало свободного участка памяти */
extern char_t __heap_start__;

/* Указатель на интерфейс для работы c мьютекс */
IEcoMutex1* g_pIMutex = 0;
/* Указатель на интерфейс для работы c семафор */
IEcoSemaphore1* g_pISemaphore = 0;

/* Указатель на интерфейсы */
IEcoVBIOS1Video* g_pIVideo = 0;
IEcoSystemTimer1* g_pISysTimer = 0;
IEcoIPCCMailbox1* g_pIMailbox = 0;

char_t g_strTask[2] = {0};

/* Проверки интерфейсов компонентов */
enum {
    TEST_BUS, TEST_MEMORY, TEST_VIDEO, TEST_REGISTRATION, TEST_QUERY,
    TEST_METHODS, TEST_IID, TEST_UNSUPPORTED, TEST_NULL, TEST_COUNT
};
static int16_t g_i16Checks[TEST_COUNT] = {0};
#define TEST_RESULT(condition) ((condition) ? 1 : -1)

#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
extern uint32_t CEcoTaskScheduler1Lab_C761620F_GetC1Count(void);
#endif

/* Проверка таблицы методов и запросов интерфейса планировщика */
static void CheckScheduler(IEcoTaskScheduler1* pIScheduler) {
    IEcoTaskScheduler1VTbl* pMethods = pIScheduler->pVTbl;
    IEcoTaskScheduler1* pISecond = 0;
    voidptr_t pUnsupported = pIScheduler;
    int16_t result = -1;

    g_i16Checks[TEST_METHODS] = TEST_RESULT(pMethods->QueryInterface && pMethods->AddRef &&
        pMethods->Release && pMethods->Init && pMethods->InitWith && pMethods->NewTask &&
        pMethods->DeleteTask && pMethods->SuspendTask && pMethods->ResumeTask &&
        pMethods->RegisterInterrupt && pMethods->UnRegisterInterrupt && pMethods->Start && pMethods->Stop);
    if (g_i16Checks[TEST_METHODS] < 0) {
        return;
    }

    result = pMethods->QueryInterface(pIScheduler, &IID_IEcoTaskScheduler1, (voidptr_t*)&pISecond);
    g_i16Checks[TEST_IID] = TEST_RESULT(result == ERR_ECO_SUCCESS && pISecond == pIScheduler);
    if (result == ERR_ECO_SUCCESS && pISecond != 0) {
        pISecond->pVTbl->Release(pISecond);
    }

    /* При отказе выходной указатель должен быть обнулён */
    result = pMethods->QueryInterface(pIScheduler, &IID_IEcoTask1, &pUnsupported);
    g_i16Checks[TEST_UNSUPPORTED] = TEST_RESULT(result == ERR_ECO_NOINTERFACE && pUnsupported == 0);
    if (result == ERR_ECO_SUCCESS && pUnsupported != 0) {
        IEcoTask1* pITask = (IEcoTask1*)pUnsupported;
        pITask->pVTbl->Release(pITask);
    }

    result = pMethods->QueryInterface(pIScheduler, &IID_IEcoTaskScheduler1, 0);
    g_i16Checks[TEST_NULL] = TEST_RESULT(result == ERR_ECO_POINTER);
}

/* Вывод строки штатным шрифтом */
static int16_t WriteText(uint8_t column, uint8_t row, uint8_t color, char_t* text) {
    uint16_t length = 0;

    while (text[length] != 0) {
        ++length;
    }
    return g_pIVideo->pVTbl->WriteString(g_pIVideo, 0, 0, column, row, color, text, length);
}

static int16_t WriteNumber(uint8_t column, uint8_t row, uint8_t color, uint32_t value) {
    char_t strNumber[11] = {0};
    uint8_t pos = 10;

    do {
        strNumber[--pos] = (char_t)('0' + value % 10);
        value /= 10;
    } while (value != 0);
    return WriteText(column, row, color, &strNumber[pos]);
}

/* Вывод результатов проверки до передачи управления планировщику */
static int16_t ShowResults(void) {
    static char_t* names[] = {
        "Interface Bus", "Memory manager", "Video interface", "Registration",
        "QueryComponent", "Scheduler methods", "Scheduler IID", "Unsupported IID", "Null output"
    };
    uint8_t white = CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE;
    uint8_t yellow = CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW;
    uint8_t green = CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_GREEN;
    uint8_t red = CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_RED;
    uint8_t passed = 0;
    uint8_t failed = 0;
    uint8_t i = 0;
    int16_t check = 0;

    if (WriteText(4, 1, yellow, "Eco.TaskScheduler1Lab") != 0 ||
        WriteText(4, 2, white, "Lab 4 - Variant 40") != 0 ||
        WriteText(4, 3, white, "Shortest Remaining Time First") != 0 ||
        WriteText(42, 1, white, "Raspberry Pi 3B") != 0 ||
        WriteText(42, 2, white, "AArch64 / bare metal") != 0 ||
        WriteText(4, 5, yellow, "ACOM UnitTest") != 0 ||
        WriteText(42, 5, yellow, "MySimpleEcoOS") != 0) {
        return -1;
    }
    for (i = 0; i < TEST_COUNT; ++i) {
        check = g_i16Checks[i];
        if (WriteText(4, 7 + 2 * i, white, names[i]) != 0 ||
            WriteText(29, 7 + 2 * i, check > 0 ? green : (check < 0 ? red : yellow),
                      check > 0 ? "PASS" : (check < 0 ? "FAIL" : "NOT RUN")) != 0) {
            return -1;
        }
        passed += (check > 0);
        failed += (check < 0);
    }
    if (WriteText(4, 26, white, "Passed") != 0 || WriteNumber(12, 26, green, passed) != 0 ||
        WriteText(20, 26, white, "Failed") != 0 || WriteNumber(29, 26, failed ? red : white, failed) != 0 ||
#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
        WriteText(42, 7, yellow, "CPU context / checking...") != 0) {
#else
        WriteText(42, 7, white, "Timer IRQ") != 0 ||
        WriteText(62, 7, yellow, "WAITING") != 0 ||
        WriteText(42, 9, white, "IRQ count") != 0 ||
        WriteText(42, 11, white, "Current task") != 0 ||
        WriteText(42, 13, white, "Activity") != 0 ||
        WriteText(42, 16, yellow, "Task execution history") != 0 ||
        WriteText(42, 21, white, "Dispatch") != 0 ||
        WriteText(62, 21, white, "Sequential") != 0 ||
        WriteText(42, 23, white, "SRTF checks") != 0 ||
        WriteText(62, 23, yellow, "PENDING") != 0) {
#endif
        return -1;
    }
    return passed == TEST_COUNT ? 0 : -1;
}

/* Последние восемь входов в функции задач */
static void ShowTask(char_t number) {
    static char_t history[30] = {0};
    static uint8_t length = 0;
    char_t name[] = "Task  ";
    uint8_t i = 0;

    if (length == sizeof(history) - 1) {
        length -= 4;
        for (i = 0; i < length; ++i) {
            history[i] = history[i + 4];
        }
    }
    if (length != 0) {
        history[length++] = ' ';
        history[length++] = '>';
        history[length++] = ' ';
    }
    history[length++] = number;
    name[5] = number;
    WriteText(62, 11, CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW, name);
    WriteText(42, 18, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, history);
}


void TimerHandler(void) {
    g_pIMutex->pVTbl->Lock(g_pIMutex);
    //g_pISemaphore->pVTbl->Wait(g_pISemaphore, 0);
    if (g_strTask[0] == '\\') {
        g_strTask[0] = '|';
    }
    else if (g_strTask[0] == '|') {
        g_strTask[0] = '/';
    }
    else if (g_strTask[0] == '/') {
        g_strTask[0] = '-';
    }
    else  {
        g_strTask[0] = '\\';
    }
    g_pIMutex->pVTbl->UnLock(g_pIMutex);
    //g_pISemaphore->pVTbl->Post(g_pISemaphore);
}

void printProgress() {
#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
    static uint32_t lastCount = 0;
    uint32_t count = CEcoTaskScheduler1Lab_C761620F_GetC1Count();

    if (count != lastCount) {
        if (lastCount == 0) {
            WriteText(62, 7, CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_GREEN, "C1 RECEIVED");
        }
        WriteNumber(62, 9, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, count);
        lastCount = count;
    }
#endif
    if (g_strTask[0] == '\\') {
        g_strTask[0] = '|';
    }
    else if (g_strTask[0] == '|') {
        g_strTask[0] = '/';
    }
    else if (g_strTask[0] == '/') {
        g_strTask[0] = '-';
    }
    else  {
        g_strTask[0] = '\\';
    }
    /* g_pIVideo->pVTbl->WriteString(g_pIVideo, 0, 0, 1, 0, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, g_strTask, 1); */
    WriteText(62, 13, CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW, g_strTask);
}

#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
/* Диагностика одного запуска. Слот 3 обозначает стек Start. */
enum { LOW, TOP, DONE, ARRIVAL, BURST, USED, SERVICE_US, RUN_FIELDS };
enum { FROM, TO, PC, SP_VALUE, NEXT_PC, NEXT_SP, IRQ_NUMBER, FINISHED, TICK, LEFT_A, LEFT_B, LEFT_C, TRACE_FIELDS };
#define ROOT_SLOT 3u
#define TRACE_SIZE 64u
extern volatile uint64_t g_xRun[3][RUN_FIELDS];
extern volatile uint64_t g_xTrace[TRACE_SIZE][TRACE_FIELDS];
extern void (*g_pJobEntry[3])(void);
extern volatile uint64_t g_xAccount[TRACE_SIZE][3][2];
extern volatile uint32_t g_u32Window[TRACE_SIZE][2];
extern volatile uint32_t g_u32Events;
extern volatile uint32_t g_u32Fault;
static volatile uint32_t g_u32Checks[9];
static volatile uint32_t g_u32Entries[3];
static volatile uint64_t g_u64Local[3];
static volatile uint64_t g_u64Sample[2][13];
static volatile uint64_t g_u64Partial;
static volatile uint64_t g_u64Witness;
static volatile uint64_t g_u64Squares;
static volatile uint32_t g_u32Witness;
static volatile uint32_t g_u32Index;
static volatile uint32_t g_u32Signal;
static volatile uint32_t g_u32Complete;
static volatile uint32_t g_u32LocalOK;
extern byte_t ProbeBegin[], ProbeEnd[];
extern void ProbeRegisters(volatile uint64_t*, uint64_t, volatile uint32_t*);

/* Два набора регистров. Окно измерения не меняет NZCV. */
__asm__(
    ".text\n.balign 4\n.type ProbeRegisters, %function\nProbeRegisters:\n"
    "stp x19,x28,[sp,#-48]!\nstr q8,[sp,#16]\n"
    "mrs x3,fpcr\nmrs x4,fpsr\nstp x3,x4,[sp,#32]\n"
    "mov x9,x1\nadd x19,x1,#2\nadd x28,x1,#4\n"
    "dup v0.2d,x9\ndup v8.2d,x19\ndup v31.2d,x28\n"
    "lsl x3,x1,#22\nmsr fpcr,x3\nlsl x3,x1,#27\nand x3,x3,#0x8000000\nmsr fpsr,x3\n"
    "cmp x1,#1\ncbz x2,ProbeEnd\n"
    "mov x6,#0\nProbeBegin:\nadd x6,x6,#1\nldr w3,[x2]\ncbz w3,ProbeBegin\n"
    "str x6,[x0,#96]\nProbeEnd:\n"
    "stp x9,x19,[x0]\nstr x28,[x0,#16]\nstr q0,[x0,#24]\n"
    "str q8,[x0,#40]\nstr q31,[x0,#56]\n"
    "mrs x3,fpcr\nmrs x4,fpsr\nmrs x5,nzcv\n"
    "stp x3,x4,[x0,#72]\nstr x5,[x0,#88]\n"
    "ldp x3,x4,[sp,#32]\nmsr fpcr,x3\nmsr fpsr,x4\n"
    "ldr q8,[sp,#16]\nldp x19,x28,[sp],#48\nret\n");

static volatile uint32_t g_u32Scenario;
static void ComputeJob(uint32_t slot);

void Task1(void) {
    volatile uint32_t n = 0;
    volatile uint64_t sum = 0;
    volatile uint32_t marks[2] = {0x1357u, 0x2468u};
    uint32_t i = 0;

    if (g_u32Scenario) {
        ComputeJob(0);
        return;
    }
    ++g_u32Entries[0];
    g_u64Local[0] = (uint64_t)&n;
    for (i = 0; i < 4096; ++i) {
        sum += ++n;
    }
    g_u32Index = n;
    g_u64Partial = sum;
    ProbeRegisters(g_u64Sample[0], 1, &g_u32Signal);
    g_u32LocalOK = n == g_u32Witness && sum == g_u64Witness &&
        marks[0] == 0x1357u && marks[1] == 0x2468u && (uint64_t)&n == g_u64Local[0];
    for (i = 0; i < 4096; ++i) {
        sum += ++n;
    }
    g_u32Index = n;
    g_u64Partial = sum;
    g_u32Complete = 1;
}

void Task2(void) {
    volatile uint64_t squares = 0;
    uint32_t i = 0;

    if (g_u32Scenario) {
        ComputeJob(1);
        return;
    }
    ++g_u32Entries[1];
    g_u64Local[1] = (uint64_t)&squares;
    if (g_u32Entries[0] == 1 && !g_u32Complete) {
        g_u32Witness = g_u32Index;
        g_u64Witness = g_u64Partial;
    }
    for (i = 1; i <= 1024; ++i) {
        squares += i * i;
    }
    g_u64Squares = squares;
    ProbeRegisters(g_u64Sample[1], 2, 0);
    g_u32Signal = 1;
}

void Task3(void) {
    volatile uint32_t i = 0;
    if (g_u32Scenario) {
        ComputeJob(2);
        return;
    }
    g_u64Local[2] = (uint64_t)&i;
    for (i = 0; i < 100; ++i) {
        ++g_u32Entries[2];
    }
}

#define WHITE CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE
#define GOLD CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW
#define GREEN CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_GREEN
#define RED CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_RED

static void CheckContext(int16_t result) {
    uint32_t i = 0;
    uint32_t n = 0;
    uint32_t stacks = 1;
    uint32_t guards = 1;
    uint32_t regs = 1;
    uint64_t value = 0;
    volatile uint64_t* p = g_xTrace[1];
    volatile uint64_t* q = g_xTrace[2];

    for (i = 0; i < 3; ++i) {
        stacks &= g_u64Local[i] >= g_xRun[i][LOW] + 64 && g_u64Local[i] < g_xRun[i][TOP] &&
            (!i || g_xRun[i][LOW] >= g_xRun[i-1][TOP]) && !(g_xRun[i][TOP] & 15u);
        if (!g_xRun[i][LOW]) {
            guards = 0;
            continue;
        }
        for (n = 0; n < 8; ++n) {
            guards &= ((volatile uint64_t*)g_xRun[i][LOW])[n] == 0xC1760000u + i * 16u + n;
        }
    }
    for (i = 0; i < 2; ++i) {
        value = i + 1;
        for (n = 0; n < 3; ++n) {
            regs &= g_u64Sample[i][n] == value + n * 2 &&
                g_u64Sample[i][3+n*2] == value + n * 2 && g_u64Sample[i][4+n*2] == value + n * 2;
        }
        regs &= g_u64Sample[i][9] == (value << 22) &&
            g_u64Sample[i][10] == (i ? 0u : 0x8000000u) &&
            g_u64Sample[i][11] == (i ? 0x20000000u : 0x60000000u);
    }
    g_u32Checks[0] = g_u32Events >= 5 && p[FROM] == 0 && p[TO] == 1 && !p[FINISHED] &&
        p[IRQ_NUMBER] && p[PC] >= (uint64_t)ProbeBegin && p[PC] < (uint64_t)ProbeEnd;
    g_u32Checks[1] = stacks;
    g_u32Checks[2] = g_u32Entries[0] == 1;
    g_u32Checks[3] = g_u32Witness && g_u32Signal && g_u32Entries[1] == 1 &&
        q[FROM] == 1 && q[TO] == 0 && q[IRQ_NUMBER] > p[IRQ_NUMBER];
    g_u32Checks[4] = g_u32Checks[0] && g_u32Complete && p[PC] == q[NEXT_PC] &&
        p[SP_VALUE] == q[NEXT_SP] && !(p[SP_VALUE] & 15u);
    g_u32Checks[5] = regs && g_u32Checks[0] && g_u64Sample[0][12] > 0;
    g_u32Checks[6] = g_u32LocalOK && g_u32Index == g_u32Witness + 4096 &&
        g_u64Witness == (uint64_t)g_u32Witness * (g_u32Witness + 1) / 2 &&
        g_u64Partial == (uint64_t)g_u32Index * (g_u32Index + 1) / 2 && g_u64Squares == 358438400u;
    g_u32Checks[7] = guards && !g_u32Fault;
    g_u32Checks[8] = !result && g_u32Entries[2] == 100 &&
        g_xRun[0][DONE] && g_xRun[1][DONE] && g_xRun[2][DONE];
}

static void ShowContext(void) {
    static char_t* names[] = {"C1 preemption", "Separate stacks", "Task1 entered once",
        "Task2 ran between", "Resume PC / SP", "GPR / SIMD / flags",
        "Locals / checksum", "Stack guards", "Task exit"};
    uint32_t i = 0;
    uint32_t passed = 0;

    for (i = 5; i < 28; ++i) {
        WriteText(42, i, WHITE, "                                    ");
    }
    WriteText(42, 5, GOLD, "CPU context");
    for (i = 0; i < 9; ++i) {
        WriteText(42, 7 + 2*i, WHITE, names[i]);
        WriteText(68, 7 + 2*i, g_u32Checks[i] ? GREEN : RED, g_u32Checks[i] ? "PASS" : "FAIL");
        passed += g_u32Checks[i];
    }
    WriteText(42, 26, WHITE, "Passed");
    WriteNumber(50, 26, GREEN, passed);
    WriteText(56, 26, WHITE, "C1 IRQ");
    WriteNumber(68, 26, GOLD, CEcoTaskScheduler1Lab_C761620F_GetC1Count());
}

extern volatile uint32_t g_u32SliceStart;
static volatile uint32_t g_u32Results[6];
static uint32_t g_u32Tested[6];
/* Функция, первая и последняя отметки внутри кванта. */
static uint32_t g_u32Owner[TRACE_SIZE];
static uint32_t g_u32First[TRACE_SIZE];
static uint32_t g_u32Last[TRACE_SIZE];
static volatile uint32_t g_u32Runs[3];
static volatile uint64_t g_u64Totals[3];
static volatile uint32_t g_u32Terms[3];
static char_t g_strHistory[6][40];
static uint32_t g_u32Switches;
static uint32_t g_u32Preemptions;

/* Входные пары (поступление, длительность), в квантах C1. */
static const uint32_t g_xCases[][3][2] = {
    {{0,3}, {1,1}, {3,1}},
    {{0,4}, {0,1}, {0,2}},
    {{0,10}, {2,1}, {4,2}},
    {{0,6}, {4,3}, {7,4}},
    {{3,3}, {0,6}, {6,2}},
    {{0,8}, {2,3}, {2,1}},
    {{1,3}, {2,5}, {4,2}}
};
static char_t* g_strCases[] = {"CPU context", "Simultaneous arrivals", "Shorter job arrives",
    "Longer job waits", "Equal remaining time", "Two arrivals at once", "Idle and completion"};
static char_t* g_strTests[] = {"Shortest first", "Shorter preempts", "Longer waits",
    "Equal keeps CPU", "Resume PC / SP", "All jobs complete"};

static void ClearRows(uint32_t first, uint32_t last) {
    uint32_t i = 0;
    for (i = first; i <= last; ++i) {
        WriteText(3, i, WHITE, "                                                                          ");
    }
}

static void ShowDecisions(uint32_t count) {
    uint32_t i = 0;
    uint32_t n = 0;
    uint32_t current = ROOT_SLOT;
    uint32_t changes = 0;
    uint32_t preemptions = 0;
    uint32_t left = 0;
    char_t history[40] = {0};
    uint32_t pos = 0;
    char_t* state = 0;

    for (n = 0; n < count; ++n) {
        current = g_xTrace[n][TO];
        if (current != g_xTrace[n][FROM] && current < ROOT_SLOT && g_xTrace[n][FROM] < ROOT_SLOT) {
            ++changes;
            preemptions += !g_xTrace[n][FINISHED];
        }
        if (pos < 38 && (current < ROOT_SLOT || n + 1 < count)) {
            history[pos++] = current == ROOT_SLOT ? '-' : '1' + current;
            history[pos++] = ' ';
        }
    }
    for (i = 0; i < 3; ++i) {
        left = count ? g_xTrace[count-1][LEFT_A+i] : g_xRun[i][BURST];
        state = count && g_xRun[i][DONE] ? "DONE   " : (!left ? "EXPIRED" : (current == i ? "RUNNING" :
            (!count || count - 1 < g_xRun[i][ARRIVAL] ? "WAITING" : "READY  ")));
        WriteText(38, 9 + i, WHITE, "   ");
        WriteNumber(38, 9+i, current == i ? GOLD : WHITE, left);
        WriteText(51, 9+i, current == i ? GOLD : WHITE, state);
        WriteNumber(65, 9+i, WHITE, count ? (uint32_t)(g_xRun[i][SERVICE_US]/1000) : 0);
    }
    WriteText(19, 14, GOLD, current == ROOT_SLOT ? "-" : (current == 0 ? "1" : (current == 1 ? "2" : "3")));
    WriteNumber(32, 14, WHITE, CEcoTaskScheduler1Lab_C761620F_GetC1Count());
    WriteNumber(51, 14, WHITE, changes);
    WriteNumber(71, 14, WHITE, preemptions);
    if (pos) {
        WriteText(29, 16, GOLD, history);
    }
    if (count && current == ROOT_SLOT && g_xRun[0][DONE] && g_xRun[1][DONE] && g_xRun[2][DONE]) {
        for (i = 0; i <= pos; ++i) {
            g_strHistory[g_u32Scenario-1][i] = history[i];
        }
    }
}

/* Обновление из задачи. Не допускаем вход другой задачи в VFB. */
static void ComputeJob(uint32_t slot) {
    volatile uint64_t sum = 0;
    uint32_t n = 0;
    uint32_t shown = 0;
    uint32_t now = 0;
    uint32_t i = 0;
    uint32_t tick = 0;
    uint32_t finished = 0;
    uint64_t mask = 0;

    ++g_u32Runs[slot];
    for (;;) {
        /* Измерение из самой задачи через IEcoSystemTimer1. */
        __asm volatile ("mrs %0, daif\nmsr daifset, #2" : "=r"(mask) :: "memory");
        tick = g_u32Events - 1;
        now = (uint32_t)g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
        if (shown != g_u32Events) {
            shown = g_u32Events;
            g_u32Owner[tick] = slot + 1;
            g_u32First[tick] = now;
            ShowDecisions(shown);
        }
        g_u32Last[tick] = now;
        finished = g_xRun[slot][USED] + 1 == g_xRun[slot][BURST] && now - g_u32SliceStart >= 85000u;
        __asm volatile ("msr daif, %0" :: "r"(mask) : "memory");
        if (finished) {
            break;
        }
        for (i = 0; i < 4096; ++i) {
            sum += ++n;
        }
    }
    g_u32Terms[slot] = n;
    g_u64Totals[slot] = sum;
}

static void ShowScenario(uint32_t test) {
    uint32_t i = 0;
    ClearRows(5, 28);
    WriteText(4, 5, GOLD, "SRTF");
    WriteNumber(10, 5, WHITE, test);
    WriteText(12, 5, WHITE, "/ 6");
    WriteText(19, 5, GOLD, g_strCases[test]);
    WriteText(51, 5, WHITE, "1 tick ~ 100 ms");
    WriteText(4, 7, WHITE, "Task      Arrival    Burst        Remaining    State         CPU ms");
    for (i = 0; i < 3; ++i) {
        WriteNumber(4, 9+i, WHITE, i+1);
        WriteNumber(14, 9+i, WHITE, g_xRun[i][ARRIVAL]);
        WriteNumber(25, 9+i, WHITE, g_xRun[i][BURST]);
    }
    WriteText(4, 14, WHITE, "Current task          IRQ           Switches         Preemptions");
    WriteText(4, 16, WHITE, "CPU by tick  (- idle)");
    WriteText(4, 19, GOLD, "SRTF UnitTest");
    ShowDecisions(0);
}

static void ShowTests(void) {
    uint32_t i = 0;
    uint32_t ok = 0;
    uint32_t x = 0;
    uint32_t y = 0;
    for (i = 0; i < 6; ++i) {
        x = i < 3 ? 4 : 42;
        y = 21 + 2 * (i % 3);
        ok = g_u32Results[i];
        WriteText(x, y, WHITE, g_strTests[i]);
        WriteText(x+24, y, !g_u32Tested[i] ? GOLD : (ok ? GREEN : RED),
            !g_u32Tested[i] ? "WAIT" : (ok ? "PASS" : "FAIL"));
    }
}

/* Свойство оценивается только там, где есть соответствующий случай. */
static void RecordCheck(uint32_t test, uint32_t ok) {
    g_u32Results[test] = ok && (!g_u32Tested[test] || g_u32Results[test]);
    g_u32Tested[test] = 1;
}

/* Сверка начислений с двумя отметками из выполнявшейся функции. */
static uint32_t CheckInterval(uint32_t t, uint32_t slot, uint32_t finished) {
    uint32_t i = 0;
    uint32_t elapsed = 0;
    uint32_t window = 0;
    uint64_t before = 0;
    uint64_t after = 0;

    if (g_u32Owner[t-1] != (slot == ROOT_SLOT ? 0 : slot + 1)) {
        return 0;
    }
    for (i = 0; i < 3; ++i) {
        before = g_xAccount[t-1][i][1];
        after = g_xAccount[t][i][1];
        if (i != slot) {
            if (after != before) {
                return 0;
            }
        }
        else {
            elapsed = g_u32Last[t-1] - g_u32First[t-1];
            /* Внутренние отметки задачи и внешние границы диспетчера. */
            window = g_u32Window[t-1][1] - g_u32Window[t-1][0];
            if (!elapsed || after <= before || after - before < elapsed ||
                after - before > window || (finished && after - before < 85000u)) {
                return 0;
            }
        }
    }
    return 1;
}

/* Проверяем выбранную строку попарно со всеми конкурентами. */
static uint32_t CheckDecision(uint32_t t, uint32_t prev, uint32_t slot, uint32_t* left) {
    const uint32_t (*pJobs)[2] = g_xCases[g_u32Scenario];
    uint32_t i = 0;
    uint32_t ok = slot == ROOT_SLOT || (left[slot] && pJobs[slot][0] <= t);
    uint32_t active = prev < ROOT_SLOT && left[prev];
    uint32_t arrival = 0;
    uint32_t kind = 2;

    for (i = 0; i < 3; ++i) {
        if (!left[i] || pJobs[i][0] > t) {
            continue;
        }
        if (active && pJobs[i][0] == t) {
            arrival = 1;
            if (left[i] < left[prev]) {
                kind = 1;
            }
            else if (left[i] == left[prev] && kind != 1) {
                kind = 3;
            }
        }
        if (slot == ROOT_SLOT || left[i] < left[slot]) {
            ok = 0;
        }
        else if (i != slot && left[i] == left[slot] && slot != prev &&
            (i == prev || pJobs[i][0] < pJobs[slot][0] ||
             (pJobs[i][0] == pJobs[slot][0] && i < slot))) {
            ok = 0;
        }
    }
    if (!active && slot < ROOT_SLOT) {
        RecordCheck(0, ok);
    }
    if (arrival) {
        RecordCheck(kind, ok);
    }
    return ok;
}

static uint32_t VerifyJobs(int16_t result) {
    const uint32_t (*pJobs)[2] = g_xCases[g_u32Scenario];
    uint32_t left[3] = {0};
    uint32_t saved[3] = {0};
    uint32_t i = 0;
    uint32_t t = 0;
    uint32_t slot = ROOT_SLOT;
    uint32_t prev = ROOT_SLOT;
    uint32_t valid = 1;
    uint32_t resumed = 0;
    volatile uint64_t* p = 0;

    if (result || g_u32Fault || g_u32Events < 2 || g_u32Events > TRACE_SIZE) {
        return 0;
    }
    for (i = 0; i < 3; ++i) {
        left[i] = pJobs[i][1];
        valid &= g_xRun[i][ARRIVAL] == pJobs[i][0] && g_xRun[i][BURST] == left[i] &&
            !g_xAccount[0][i][1];
    }
    for (t = 0; t < g_u32Events; ++t) {
        p = g_xTrace[t];
        if (p[FROM] != prev || p[TO] > ROOT_SLOT || p[TICK] != t) {
            return 0;
        }
        slot = p[TO];
        if (t) {
            valid &= CheckInterval(t, prev, p[FINISHED]);
            valid &= p[IRQ_NUMBER] == g_xTrace[t-1][IRQ_NUMBER] + 1;
        }
        valid &= p[FINISHED] == (prev < ROOT_SLOT && !left[prev]);
        for (i = 0; i < 3; ++i) {
            valid &= p[LEFT_A+i] == left[i] && g_xAccount[t][i][0] == pJobs[i][1] - left[i];
        }
        valid &= CheckDecision(t, prev, slot, left);
        if (prev < ROOT_SLOT && slot < ROOT_SLOT && slot != prev) {
            ++g_u32Switches;
            if (left[prev]) {
                ++g_u32Preemptions;
                saved[prev] = t;
            }
        }
        if (slot < ROOT_SLOT) {
            if (!left[slot]) {
                return 0;
            }
            if (saved[slot]) {
                resumed = g_xTrace[saved[slot]][PC] == p[NEXT_PC] &&
                    g_xTrace[saved[slot]][SP_VALUE] == p[NEXT_SP];
                RecordCheck(4, resumed);
                valid &= resumed;
                saved[slot] = 0;
            }
            --left[slot];
        }
        prev = slot;
    }
    for (i = 0; i < 3; ++i) {
        for (t = 0; t < 8; ++t) {
            valid &= ((volatile uint64_t*)g_xRun[i][LOW])[t] == 0xC1760000u + i * 16u + t;
        }
        valid &= !left[i] && !saved[i] && g_xRun[i][DONE] && g_xRun[i][USED] == pJobs[i][1] &&
            g_xRun[i][SERVICE_US] == g_xAccount[g_u32Events-1][i][1] &&
            g_u32Runs[i] == 1 && g_u32Terms[i] > 0 &&
            g_u64Totals[i] == (uint64_t)g_u32Terms[i] * (g_u32Terms[i] + 1u) / 2;
    }
    return valid && slot == ROOT_SLOT;
}

static void WaitPage(uint32_t ticks) {
    uint32_t start = CEcoTaskScheduler1Lab_C761620F_GetC1Count();
    while (CEcoTaskScheduler1Lab_C761620F_GetC1Count() - start < ticks) {
        __asm volatile ("wfi" ::: "memory");
    }
}

/* Сохранённые результаты, по одному символу на квант. */
static void ShowHistory(void) {
    uint32_t i = 0;
    uint32_t j = 0;
    uint32_t row = 0;
    uint32_t col = 0;

    ClearRows(5, 28);
    WriteText(4, 5, GOLD, "SRTF   /   Recorded execution");
    WriteText(4, 7, WHITE, "Run    T1      T2      T3       CPU by tick");
    for (i = 0; i < 6; ++i) {
        row = 9 + i * 3;
        WriteNumber(4, row, GOLD, i+1);
        for (j = 0; j < 3; ++j) {
            col = 11 + 8*j;
            WriteNumber(col, row, WHITE, g_xCases[i+1][j][0]);
            WriteText(col+1, row, WHITE, "/");
            WriteNumber(col+2, row, WHITE, g_xCases[i+1][j][1]);
        }
        WriteText(36, row, GOLD, g_strHistory[i]);
    }
    WriteText(4, 27, WHITE, "Arrival/Burst in C1 ticks       - idle    1 tick ~ 100 ms");
}

static void RunSuite(IEcoTaskScheduler1* pIScheduler) {
    uint32_t i = 0;
    uint32_t test = 0;
    uint32_t valid = 0;
    uint32_t all = 1;
    uint32_t passed = 0;
    int16_t result = -1;

    g_pJobEntry[0] = Task1;
    g_pJobEntry[1] = Task2;
    g_pJobEntry[2] = Task3;
    for (test = 0; test <= 6; ++test) {
        g_u32Scenario = test;
        for (i = 0; i < 3; ++i) {
            g_xRun[i][ARRIVAL] = g_xCases[test][i][0];
            g_xRun[i][BURST] = g_xCases[test][i][1];
            g_u32Runs[i] = 0;
            g_u32Terms[i] = 0;
        }
        if (test) {
            for (i = 0; i < TRACE_SIZE; ++i) {
                g_u32Owner[i] = 0;
            }
            ShowScenario(test);
            ShowTests();
        }
        result = pIScheduler->pVTbl->Start(pIScheduler);
        if (!test) {
            CheckContext(result);
            ShowContext();
            if (result) {
                return;
            }
            WaitPage(25);
            continue;
        }
        valid = VerifyJobs(result);
        all &= valid;
        ShowDecisions(g_u32Events);
        if (test == 6 || !valid) {
            RecordCheck(5, all);
        }
        ShowTests();
        WriteText(42, 19, valid ? GREEN : RED, valid ? "Run complete" : "Run failed");
        if (result) {
            return;
        }
        WaitPage(13);
    }
    for (i = 0; i < 9; ++i) {
        passed += (g_i16Checks[i] > 0) + g_u32Checks[i];
    }
    for (i = 0; i < 6; ++i) {
        passed += g_u32Results[i];
    }
    for (;;) {
        ClearRows(5, 28);
        WriteText(4, 5, GOLD, "SRTF   /   Summary");
        WriteText(4, 8, WHITE, "ACOM + CPU context + SRTF");
        WriteNumber(42, 8, passed == 24 ? GREEN : RED, passed);
        WriteText(45, 8, WHITE, "/ 24");
        WriteText(4, 11, WHITE, "SRTF task switches");
        WriteNumber(42, 11, GOLD, g_u32Switches);
        WriteText(4, 13, WHITE, "Preemptions");
        WriteNumber(42, 13, GOLD, g_u32Preemptions);
        WriteText(4, 15, WHITE, "System Timer C1 IRQ");
        WriteText(4, 19, GOLD, "SRTF UnitTest");
        ShowTests();
        for (i = 0; i < 60; ++i) {
            WriteNumber(42, 15, WHITE, CEcoTaskScheduler1Lab_C761620F_GetC1Count());
            WaitPage(1);
        }
        ClearRows(5, 28);
        ShowResults();
        ShowContext();
        WaitPage(40);
        ShowHistory();
        WaitPage(65);
    }
}
#else
void Task1() {
    uint64_t currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    uint64_t endTime = currentTime +  5000000ul;
    uint64_t changeTime = currentTime;
    /* g_pIVideo->pVTbl->WriteString(g_pIVideo, 0, 0, 0, 0, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, "1", 1); */
    ShowTask('1');
    while ( endTime >= currentTime) {
        /* if (changeTime >= currentTime) { */
        if (currentTime >= changeTime) {
            printProgress();
            /* changeTime += 50000ul; */
            changeTime = currentTime + 50000ul;
        }
        currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    }
}

void Task2() {
    uint64_t currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    uint64_t endTime = currentTime +  5000000ul;
    uint64_t changeTime = currentTime;
    /* g_pIVideo->pVTbl->WriteString(g_pIVideo, 0, 0, 0, 0, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, "2", 1); */
    ShowTask('2');
    while ( endTime >= currentTime) {
        /* if (changeTime >= currentTime) { */
        if (currentTime >= changeTime) {
            printProgress();
            /* changeTime += 50000ul; */
            changeTime = currentTime + 50000ul;
        }
        currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    }
}

void Task3() {
    uint64_t currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    uint64_t endTime = currentTime +  5000000ul;
    uint64_t changeTime = currentTime;
    /* g_pIVideo->pVTbl->WriteString(g_pIVideo, 0, 0, 0, 0, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, "3", 1); */
    ShowTask('3');
    while ( endTime >= currentTime) {
        /* if (changeTime >= currentTime) { */
        if (currentTime >= changeTime) {
            printProgress();
            /* changeTime += 50000ul; */
            changeTime = currentTime + 50000ul;
        }
        currentTime = g_pISysTimer->pVTbl->get_SingleTimerCounter(g_pISysTimer);
    }
}
#endif

/*
 *
 * <сводка>
 *   Функция SetScreenResolution
 * </сводка>
 *
 * <описание>
 *   Функция изменяет разрешение экрана через интерфейс почтового ящика
 *   прошивки (IEcoIPCCMailbox1).
 * </описание>
 *
 */
void SetScreenResolution(uint32_t width, uint32_t height) {
    uint32_t buffer[5] = { 0 };
    if (g_pIMailbox == 0) {
        return;
    }
    /* Установка физического разрешения экрана */
    g_pIMailbox->pVTbl->ProcessingByArgs(g_pIMailbox, ECO_MB_CHANNEL_PROPERTY_ARM, &buffer[0], 5, ECO_MB_CHANNEL_PROPERTY_SET_PHYSICAL_WIDTH_HEIGHT, 8, 8, width, height);
    /* Установка виртуального разрешения экрана */
    g_pIMailbox->pVTbl->ProcessingByArgs(g_pIMailbox, ECO_MB_CHANNEL_PROPERTY_ARM, &buffer[0], 5, ECO_MB_CHANNEL_PROPERTY_SET_VIRTUAL_WIDTH_HEIGHT, 8, 8, width, height);
}

/*
 *
 * <сводка>
 *   Функция EcoMain
 * </сводка>
 *
 * <описание>
 *   Функция EcoMain - точка входа
 * </описание>
 *
 */
int16_t EcoMain(IEcoUnknown* pIUnk) {
    int16_t tasks = -1;
    int16_t result = -1;
    /* Указатель на системный интерфейс */
    IEcoSystem1* pISys = 0;
    /* Указатель на интерфейс работы с системной интерфейсной шиной */
    IEcoInterfaceBus1* pIBus = 0;
    /* Указатель на интерфейс работы с памятью */
    IEcoMemoryAllocator1* pIMem = 0;
    IEcoMemoryManager1* pIMemMgr = 0;
    IEcoInterfaceBus1MemExt* pIMemExt = 0;
    IEcoVirtualMemory1* pIVrtMem = 0;
    /* Указатель на интерфейс для работы с планировщиком */
    IEcoTaskScheduler1* pIScheduler = 0;
    IEcoTask1* pITask1 = 0;
    IEcoTask1* pITask2 = 0;
    IEcoTask1* pITask3 = 0;
    /* Указатель на интерфейс для работы c буфером кадров видеоустройства */
    IEcoVFB1* pIVFB = 0;
    /* ECO_VFB_1_SCREEN_MODE xScreenMode = {0}; */
    IEcoVBIOS1Video* pIVideo = 0;
    /* Указатель на интерфейс для работы c системным таймером */
    IEcoSystemTimer1* pISysTimer = 0;
    /* Указатель на интерфейс для работы c таймером */
    IEcoTimer1* pITimer = 0;
    int16_t memoryResult = -1;
    int16_t expandResult = -1;

    /* char_t* strHello = "Hello, World!"; */
    /* uint16_t offset = 0; */
    /* uint16_t x1 = 0; */
    /* uint16_t y1 = 32; */
    /* uint16_t x2 = 70; */
    /* byte_t color = 170; */ /* 3-3-2 bit RGB */

    /* Создание экземпляра интерфейсной шины */
    result = GetIEcoComponentFactoryPtr_00000000000000000000000042757331->pVTbl->Alloc(GetIEcoComponentFactoryPtr_00000000000000000000000042757331, 0, 0, &IID_IEcoInterfaceBus1, (void **)&pIBus);
    g_i16Checks[TEST_BUS] = TEST_RESULT(result == 0 && pIBus != 0 && pIBus->pVTbl != 0 &&
        pIBus->pVTbl->RegisterComponent && pIBus->pVTbl->QueryComponent &&
        pIBus->pVTbl->QueryInterface && pIBus->pVTbl->Release);
    /* Проверка */
    /* if (result != 0 && pIBus == 0) { */
    if (g_i16Checks[TEST_BUS] < 0) {
        /* Освобождение в случае ошибки */
        if (pIBus == 0 || pIBus->pVTbl == 0 || pIBus->pVTbl->Release == 0) { return -1; }
        goto Release;
    }

    /* Регистрация статического компонента для работы с памятью */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoMemoryManager1, (IEcoUnknown*)GetIEcoComponentFactoryPtr_0000000000000000000000004D656D31);
    memoryResult = result;
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoMemoryManager1Lab, (IEcoUnknown*)GetIEcoComponentFactoryPtr_81589BFED0B84B1194524BEE623E1838);
    g_i16Checks[TEST_MEMORY] = TEST_RESULT(memoryResult == 0 && result == 0);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Регистрация статического компонента для работы с ящиком прошивки */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoIPCCMailbox1, (IEcoUnknown*)GetIEcoComponentFactoryPtr_F10BC39A4F2143CF8A1E104650A2C302);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Запрос расширения интерфейсной шины */
    result = pIBus->pVTbl->QueryInterface(pIBus, &IID_IEcoInterfaceBus1MemExt, (void**)&pIMemExt);
    if (result == 0 && pIMemExt != 0) {
        /* Установка расширения менаджера памяти */
        /* pIMemExt->pVTbl->set_Manager(pIMemExt, &CID_EcoMemoryManager1); */
        memoryResult = pIMemExt->pVTbl->set_Manager(pIMemExt, &CID_EcoMemoryManager1);
        //pIMemExt->pVTbl->set_Manager(pIMemExt, &CID_EcoMemoryManager1Lab);
        /* Установка разрешения расширения пула */
        /* pIMemExt->pVTbl->set_ExpandPool(pIMemExt, 1); */
        expandResult = pIMemExt->pVTbl->set_ExpandPool(pIMemExt, 1);
    }

    /* Получение интерфейса управления памятью */
    /* pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoMemoryManager1, 0, &IID_IEcoMemoryManager1, (void**) &pIMemMgr); */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoMemoryManager1, 0, &IID_IEcoMemoryManager1, (void**) &pIMemMgr);
    g_i16Checks[TEST_MEMORY] = TEST_RESULT(g_i16Checks[TEST_MEMORY] > 0 &&
        memoryResult == 0 && expandResult == 0 && result == 0 && pIMemMgr != 0);
    //pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoMemoryManager1Lab, 0, &IID_IEcoMemoryManager1, (void**) &pIMemMgr);
    if (result != 0 || pIMemMgr == 0) {
        /* Возврат в случае ошибки */
        return result;
    }

    /* Выделение области памяти 512 КБ */
    /* pIMemMgr->pVTbl->Init(pIMemMgr, &__heap_start__, 0x080000); */
    result = pIMemMgr->pVTbl->Init(pIMemMgr, &__heap_start__, 0x080000);
    g_i16Checks[TEST_MEMORY] = TEST_RESULT(g_i16Checks[TEST_MEMORY] > 0 && result == 0);
    if (result != 0) {
        goto Release;
    }

    /* Получение интерфейса для работы с виртуальной памятью */
    result = pIMemMgr->pVTbl->QueryInterface(pIMemMgr, &IID_IEcoVirtualMemory1, (void**)&pIVrtMem);
    if (result == 0 && pIVrtMem != 0) {
        /* Инициализация виртуальной памяти */
        result = pIVrtMem->pVTbl->Init(pIVrtMem);
        /* TO DO */
    }
    /* Регистрация статического компонента для работы с планировщиком */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoTaskScheduler1Lab, (IEcoUnknown*)GetIEcoComponentFactoryPtr_902ABA722D34417BB714322CC761620F);
    g_i16Checks[TEST_REGISTRATION] = TEST_RESULT(result == 0);
    /* Проверка */
    /* if (result != 0) { */
        /* Освобождение в случае ошибки */
        /* goto Release; */
    /* } */

    /* Регистрация статического компонента для работы с таймером */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoTimer1, (IEcoUnknown*)GetIEcoComponentFactoryPtr_8DB93F3DF5B947D4A67F7C100B569723);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Регистрация статического компонента для работы с VBF */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoVFB1, (IEcoUnknown*)GetIEcoComponentFactoryPtr_939B1DCDB6404F7D9C072291AF252188);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Регистрация статического компонента для работы с мьютекс */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoMutex1Lab, (IEcoUnknown*)GetIEcoComponentFactoryPtr_2F48BBCBE4884CC08ECFC45990017215);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Регистрация статического компонента для работы с семафор */
    result = pIBus->pVTbl->RegisterComponent(pIBus, &CID_EcoSemaphore1Lab, (IEcoUnknown*)GetIEcoComponentFactoryPtr_0741985B8FD0476C867CAE177CD26E7C);
    /* Проверка */
    if (result != 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Получение интерфейса для работы с планировщиком */
    if (g_i16Checks[TEST_REGISTRATION] < 0) {
        goto SchedulerChecked;
    }
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoTaskScheduler1Lab, 0, &IID_IEcoTaskScheduler1, (void**) &pIScheduler);
    g_i16Checks[TEST_QUERY] = TEST_RESULT(result == 0 && pIScheduler != 0 && pIScheduler->pVTbl != 0);
    /* Проверка */
    /* if (result != 0 || pIScheduler == 0) { */
        /* Освобождение в случае ошибки */
        /* goto Release; */
    /* } */
    if (g_i16Checks[TEST_QUERY] < 0) {
        goto SchedulerChecked;
    }
    CheckScheduler(pIScheduler);
    if (g_i16Checks[TEST_METHODS] < 0) {
        goto SchedulerChecked;
    }

    /* Инициализация */
//    pIScheduler->pVTbl->InitWith(pIScheduler, pIBus, &__heap_start__+0x090000, 0x080000);
    tasks = pIScheduler->pVTbl->InitWith(pIScheduler, pIBus, &__heap_start__+0x090000, 0x080000);

    /* Создание статических задач */
//    pIScheduler->pVTbl->NewTask(pIScheduler, Task1, 0, 0x100, &pITask1);
    if (tasks == 0) {
        tasks = pIScheduler->pVTbl->NewTask(pIScheduler, Task1, 0, 0x100, &pITask1);
    }
//    pIScheduler->pVTbl->NewTask(pIScheduler, Task2, 0, 0x100, &pITask2);
    if (tasks == 0) {
        tasks = pIScheduler->pVTbl->NewTask(pIScheduler, Task2, 0, 0x100, &pITask2);
    }
//    pIScheduler->pVTbl->NewTask(pIScheduler, Task3, 0, 0x100, &pITask3);
    if (tasks == 0) {
        tasks = pIScheduler->pVTbl->NewTask(pIScheduler, Task3, 0, 0x100, &pITask3);
    }

SchedulerChecked:
    /* Получение интерфейса для работы с мьютекс */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoMutex1Lab, 0, &IID_IEcoMutex1, (void**) &g_pIMutex);
    /* Проверка */
    if (result != 0 || g_pIMutex == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Получение интерфейса для работы с семафор */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoSemaphore1Lab, 0, &IID_IEcoSemaphore1, (void**) &g_pISemaphore);
    /* Проверка */
    if (result != 0 || g_pISemaphore == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Получение интерфейса для работы с системным таймером */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoTimer1, 0, &IID_IEcoSystemTimer1, (void**) &pISysTimer);
    /* Проверка */
    if (result != 0 || pISysTimer == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }
    g_pISysTimer = pISysTimer;

    /* Получение интерфейса для работы с почтовым ящиком прошивки */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoIPCCMailbox1, 0, &IID_IEcoIPCCMailbox1, (void**) &g_pIMailbox);
    /* Проверка */
    if (result != 0 || g_pIMailbox == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Установка обработчика прерывания программируемого таймера */
    result = pISysTimer->pVTbl->QueryInterface(pISysTimer, &IID_IEcoTimer1, (void**)&pITimer);
    /* Проверка */
    if (result != 0 || pITimer == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    pITimer->pVTbl->set_Interval(pITimer, 100000);
    pITimer->pVTbl->set_IrqHandler(pITimer, TimerHandler);
    pITimer->pVTbl->Start(pITimer);

    /* Получение интерфейса для работы с видео сервисами VBF */
    result = pIBus->pVTbl->QueryComponent(pIBus, &CID_EcoVFB1, 0, &IID_IEcoVFB1, (void**) &pIVFB);
    /* Проверка */
    if (result != 0 || pIVFB == 0) {
        /* Освобождение в случае ошибки */
        goto Release;
    }

    /* Получение информации о текущем режиме экрана */
    /* Смена разрешения экрана на 1280x720 через почтовый ящик */
    /* SetScreenResolution(1280, 720); */
    /* result = pIVFB->pVTbl->get_Mode(pIVFB, &xScreenMode); */
    /* pIVFB->pVTbl->Create(pIVFB, 0, 0, xScreenMode.Width, xScreenMode.Height); */
    /* result = pIVFB->pVTbl->QueryInterface(pIVFB, &IID_IEcoVBIOS1Video, (void**) &pIVideo); */

    /* pIVideo->pVTbl->WriteString(pIVideo, 0, 0, 4, 5, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, strHello, 13); */

    /* Вывод 1 строки "Эко ОС!!!" - кодовая страница 1251 */
    /* pIVideo->pVTbl->WriteString(pIVideo, 0, 0, 0, 1, CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW, "\xdd\xea\xee\x20\xce\xd1\x21\x21\x21", 9); */

    /* Рисуем линию - подчеркивание */
    /* for (offset = x1; offset <= x2; offset++) { */
        /* pIVideo->pVTbl->WriteDot(pIVideo, color, 0, offset, y1); */
    /* } */

    /* Вывод 4 строки "Привет Мир!" */
    /* pIVideo->pVTbl->WriteString(pIVideo, 0, 0, 4, 4, CHARACTER_ATTRIBUTE_FORE_COLOR_GREEN, "\xcf\xf0\xe8\xe2\xe5\xf2\x20\xcc\xe8\xf0\x21", 11); */
    /* pIVideo->pVTbl->WriteString(pIVideo, 0, 0, 4, 5, CHARACTER_ATTRIBUTE_FORE_COLOR_WHITTE, strHello, 13); */

    /* Возврат разрешения экрана на 640x480 через почтовый ящик */
    SetScreenResolution(640, 480);
    /* result = pIVFB->pVTbl->get_Mode(pIVFB, &xScreenMode); */
    /* pIVFB->pVTbl->Create(pIVFB, 0, 0, xScreenMode.Width, xScreenMode.Height); */
    result = pIVFB->pVTbl->Create(pIVFB, 0, 0, 640, 480);
    if (result != 0) {
        g_i16Checks[TEST_VIDEO] = -1;
        goto Release;
    }
    result = pIVFB->pVTbl->QueryInterface(pIVFB, &IID_IEcoVBIOS1Video, (void**)&pIVideo);
    g_i16Checks[TEST_VIDEO] = TEST_RESULT(result == 0 && pIVideo != 0 &&
        pIVideo->pVTbl != 0 && pIVideo->pVTbl->WriteString != 0);
    if (g_i16Checks[TEST_VIDEO] < 0) {
        goto Release;
    }

    g_pIVideo = pIVideo;
    result = ShowResults();
#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
    /* Результаты контекста выводятся после возврата из Start. */
#else
    WriteText(62, 7, CHARACTER_ATTRIBUTE_FORE_COLOR_YELLOW, "NOT RUN");
#endif
    if (result == 0 && tasks == 0 && pITask1 && pITask2 && pITask3 &&
        pITask1 != pITask2 && pITask2 != pITask3 && pITask1 != pITask3) {
        //pIScheduler->pVTbl->Start(pIScheduler);
#if defined(ECO_QEMU_C1) && defined(ECO_AARCH64) && defined(ECO_BCM283X)
        RunSuite(pIScheduler);
#else
        result = pIScheduler->pVTbl->Start(pIScheduler);
#endif
    }
    else {
        WriteText(42, 26, CHARACTER_ATTRIBUTE_FORE_COLOR_LIGHT_RED, "Dispatch stopped");
    }

    while(1) {
        asm volatile ("NOP\n\t" ::: "memory");
    }

Release:

    /* Освобождение интерфейса для работы с почтовым ящиком прошивки */
    if (g_pIMailbox != 0) {
        g_pIMailbox->pVTbl->Release(g_pIMailbox);
    }

    /* Освобождение интерфейса для работы с интерфейсной шиной */
    if (pIBus != 0) {
        pIBus->pVTbl->Release(pIBus);
    }

    /* Освобождение интерфейса работы с памятью */
    if (pIMem != 0) {
        pIMem->pVTbl->Release(pIMem);
    }

    /* Освобождение интерфейса VFB */
    if (pIVFB != 0) {
        pIVFB->pVTbl->Release(pIVFB);
    }

    /* Освобождение системного интерфейса */
    if (pISys != 0) {
        pISys->pVTbl->Release(pISys);
    }

    return result;
}

