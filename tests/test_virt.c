// SPDX-License-Identifier: GPL-2.0-only
/*
 * test_virt.c - virtual machine detection (dcc-virt.h, 1.51.0)
 *
 * Usage: test_virt   (run in an empty directory; built with
 *        DCC_VIRT_ROOT="root", i.e. a fake /proc and /sys below ./root)
 */
#include "dcc-virt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int fails = 0;
#define CHECK(c, m) do { if (c) printf("PASS  %s\n", m); else { printf("FAIL  %s\n", m); fails++; } } while (0)

static void put(const char *path, const char *text) {
    char full[256];
    snprintf(full, sizeof full, "root%s", path);
    FILE *f = fopen(full, "w");
    if (f) { fputs(text, f); fclose(f); }
}

/* DMI fields as a laptop or VM would have them ("" = file missing) */
static void dmi(const char *sys_vendor, const char *product, const char *board, const char *bios) {
    const char *names[] = { "sys_vendor", "product_name", "board_vendor", "bios_vendor" };
    const char *vals[] = { sys_vendor, product, board, bios };
    for (int i = 0; i < 4; i++) {
        char path[128];
        snprintf(path, sizeof path, "root/sys/class/dmi/id/%s", names[i]);
        remove(path);
        if (vals[i][0]) {
            char text[160];
            snprintf(text, sizeof text, "%s\n", vals[i]);
            put(path + 4, text);
        }
    }
}

static int same(const char *a, const char *b) { return a && b && !strcmp(a, b); }

int main(void) {
    mkdir("root", 0755); mkdir("root/proc", 0755); mkdir("root/sys", 0755);
    mkdir("root/sys/class", 0755); mkdir("root/sys/class/dmi", 0755); mkdir("root/sys/class/dmi/id", 0755);

    /* --- DMI names --- */
    dmi("Notebook", "X580WNT-G", "Notebook", "INSYDE Corp.");
    CHECK(dcc_virt_dmi_name() == NULL, "Clevo notebook: not a VM by DMI");
    dmi("innotek GmbH", "VirtualBox", "Oracle Corporation", "innotek GmbH");
    CHECK(same(dcc_virt_dmi_name(), "VirtualBox"), "VirtualBox by DMI");
    dmi("QEMU", "Standard PC (Q35 + ICH9, 2009)", "", "SeaBIOS");
    CHECK(same(dcc_virt_dmi_name(), "QEMU/KVM"), "QEMU by DMI");
    dmi("VMware, Inc.", "VMware Virtual Platform", "Intel Corporation", "Phoenix Technologies LTD");
    CHECK(same(dcc_virt_dmi_name(), "VMware"), "VMware by DMI");
    dmi("Microsoft Corporation", "Virtual Machine", "Microsoft Corporation", "Microsoft Corporation");
    CHECK(same(dcc_virt_dmi_name(), "Hyper-V"), "Hyper-V by DMI");
    dmi("Microsoft Corporation", "Surface Laptop 5", "Microsoft Corporation", "Microsoft Corporation");
    CHECK(dcc_virt_dmi_name() == NULL, "Surface (Microsoft hardware) is not Hyper-V");
    dmi("", "", "", "");
    CHECK(dcc_virt_dmi_name() == NULL, "no DMI files: not a VM by DMI");

    /* --- the CPU flag --- */
    CHECK(dcc_virt_cpu_flag() == 0, "no /proc/cpuinfo: no hypervisor flag");
    put("/proc/cpuinfo", "processor\t: 0\nflags\t\t: fpu vme sse2 ht syscall nx lm\n");
    CHECK(dcc_virt_cpu_flag() == 0, "real CPU flags: no hypervisor flag");
    put("/proc/cpuinfo", "processor\t: 0\nflags\t\t: fpu vme notahypervisor hypervisors\n");
    CHECK(dcc_virt_cpu_flag() == 0, "only whole words count");
    put("/proc/cpuinfo", "processor\t: 0\nflags\t\t: fpu vme sse2 hypervisor lahf_lm\n");
    CHECK(dcc_virt_cpu_flag() == 1, "hypervisor flag in the middle");
    put("/proc/cpuinfo", "processor\t: 0\nflags\t\t: fpu vme sse2 hypervisor\n");
    CHECK(dcc_virt_cpu_flag() == 1, "hypervisor flag at the end of the line");

    /* --- the result: flag without known DMI names (checked once per process) --- */
    char name[64];
    CHECK(dcc_virt_detect(name, sizeof name) == 1 && same(name, "unknown hypervisor"),
          "CPU flag alone: a VM with an unknown hypervisor");
    dmi("innotek GmbH", "VirtualBox", "", "");
    CHECK(dcc_virt_detect(name, sizeof name) == 1 && same(name, "unknown hypervisor"),
          "the result is kept for the process");

    return fails ? 1 : 0;
}
