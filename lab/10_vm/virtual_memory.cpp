// ═══════════════════════════════════════════════════════════════════
// 虚拟内存观测实验
//
// 四个要观察的现象：
//   ① 进程地址空间的分区（代码段/数据段/堆/栈/映射区）
//   ② 栈向下增长，堆向上增长
//   ③ 虚拟地址远大于物理内存 —— 说明是"虚拟"的
//   ④ /proc/self/maps 能看到真实的内存映射
// ═══════════════════════════════════════════════════════════════════
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// ── 全局变量：分布在不同段 ──
int         g_initialized   = 1;        // .data  （已初始化数据段）
int         g_uninitialized;            // .bss   （未初始化数据段，自动清零）
const int   g_const         = 2;        // .rodata（只读数据段）

// 递归函数：观察栈的增长方向
void dump_stack(int depth, void* parent) {
    int local = depth;
    std::cout << "  深度 " << depth << ": &local = " << &local;
    if (parent != nullptr) {
        std::cout << "   比上一层" << (reinterpret_cast<char*>(&local) < parent ? "小（向下）" : "大（向上）");
    }
    std::cout << "\n";
    if (depth < 3) {
        dump_stack(depth + 1, &local);
    }
}

int main() {
    std::cout << "══════ 实验 1：进程地址空间分区 ══════\n";
    std::cout << "（注意各段地址的量级：代码/数据在低地址，堆在上，栈在最高）\n\n";

    int         stack_var = 10;
    static int  static_var = 20;
    int*        heap1 = new int(30);
    int*        heap2 = new int(40);

    const char* str_literal = "hello";      // 字符串字面量 → .rodata
    char*       cstr = new char[32];
    std::strcpy(cstr, "heap string");

    printf("  main 函数地址   : %p   （代码段 .text）\n", (void*)&main);
    printf("  全局已初始化    : %p   （.data）\n", (void*)&g_initialized);
    printf("  全局未初始化    : %p   （.bss）\n", (void*)&g_uninitialized);
    printf("  全局常量        : %p   （.rodata）\n", (void*)&g_const);
    printf("  字符串字面量    : %p   （.rodata）\n", (void*)str_literal);
    printf("  静态局部变量    : %p   （.data/.bss）\n", (void*)&static_var);
    printf("  堆 heap1        : %p   （堆）\n", (void*)heap1);
    printf("  堆 heap2        : %p   （堆，比 heap1 大？）\n", (void*)heap2);
    printf("  栈 stack_var    : %p   （栈）\n", (void*)&stack_var);
    printf("\n");

    std::cout << "══════ 实验 2：栈向下增长 ══════\n";
    dump_stack(0, nullptr);
    std::cout << "\n";

    std::cout << "══════ 实验 3：堆向上增长（连续 new）══════\n";
    {
        std::vector<int*> ptrs;
        for (int i = 0; i < 5; ++i) {
            ptrs.push_back(new int(i));
            printf("  new int(%d) → %p\n", i, (void*)ptrs.back());
        }
        for (int* p : ptrs) delete p;
        std::cout << "  → 地址递增 = 堆向上扩展\n";
    }
    std::cout << "\n";

    std::cout << "══════ 实验 4：虚拟地址 vs 物理内存 ══════\n";
    {
        // 申请 1GB 虚拟内存（但不写它）
        constexpr std::size_t kSize = 1ULL * 1024 * 1024 * 1024;
        void* big = std::malloc(kSize);
        if (big) {
            printf("  malloc(1GB) 返回地址: %p\n", big);
            std::cout << "  → 地址看起来正常，但此刻几乎没占用物理内存\n";
            std::cout << "  → 这是【虚拟内存】：物理页在真正访问时才分配（缺页中断）\n";

            // 只写第一页（4KB）—— 只有这一页变成真实物理内存
            std::memset(big, 1, 4096);
            std::cout << "  → 只写了 4KB，就只有那一页真正分配了物理内存\n";
            std::free(big);
        } else {
            std::cout << "  malloc(1GB) 失败\n";
        }
        std::cout << "\n";
    }

    std::cout << "══════ 实验 5：看真实的映射 /proc/self/maps ══════\n";
    {
        std::cout << "  当前 pid = " << getpid() << "\n";
        std::ifstream maps("/proc/self/maps");
        if (!maps) {
            std::cout << "  /proc/self/maps 打不开\n";
        } else {
            std::string line;
            int shown = 0;
            std::cout << "\n";
            std::cout << "  ── 前 8 行（代码段、只读段等）──\n";
            while (std::getline(maps, line) && shown < 8) {
                std::cout << "  " << line << "\n";
                ++shown;
            }
            std::cout << "\n  ── 只看 [heap] 和 [stack] 行 ──\n";
            maps.clear();
            maps.seekg(0);
            while (std::getline(maps, line)) {
                if (line.find("[heap]") != std::string::npos ||
                    line.find("[stack]") != std::string::npos) {
                    std::cout << "  " << line << "\n";
                }
            }
            std::cout << "\n  → 每一行是【一段虚拟地址范围】+ 权限(rwxp) + 映射来源\n";
            std::cout << "  → 这些范围加起来可能远大于物理内存 — 这就是虚拟内存\n";
        }
    }

    delete heap1;
    delete heap2;
    delete[] cstr;

    std::cout << "\n全部实验完成\n";
    return 0;
}
