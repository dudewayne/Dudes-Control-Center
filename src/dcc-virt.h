// SPDX-License-Identifier: GPL-2.0-only
/* dcc-virt.h - is this a virtual machine, and which one (1.51.0)
 *
 * In a VM there are no fans, no keyboard controller and usually no cpufreq
 * driver or temperature sensor. The daemons, the GUI and the system report
 * use this to say so once instead of reporting every missing part as an
 * error. It only changes messages, never what the programs control.
 *
 * Detection, like systemd-detect-virt: the "hypervisor" CPU flag in
 * /proc/cpuinfo (x86), plus the DMI vendor and product names, which also
 * give the name. Header only, so every program can use it without another
 * source file. DCC_VIRT_ROOT puts the paths below a test directory. */
#ifndef DCC_VIRT_H
#define DCC_VIRT_H

#include <stdio.h>
#include <string.h>
#include <ctype.h>

#ifndef DCC_VIRT_ROOT
#define DCC_VIRT_ROOT ""
#endif

/* Case-insensitive "does hay contain needle" (strcasestr needs _GNU_SOURCE) */
static inline int dcc_virt_contains(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* First line of a file below DCC_VIRT_ROOT, without the newline ("" if unreadable) */
static inline void dcc_virt_read_line(const char *path, char *out, size_t size) {
    char full[256];
    out[0] = '\0';
    snprintf(full, sizeof full, "%s%s", DCC_VIRT_ROOT, path);
    FILE *f = fopen(full, "r");
    if (!f) return;
    if (!fgets(out, (int)size, f)) out[0] = '\0';
    fclose(f);
    out[strcspn(out, "\r\n")] = '\0';
}

/* Does /proc/cpuinfo list the "hypervisor" flag? */
static inline int dcc_virt_cpu_flag(void) {
    char full[256], line[4096];
    int found = 0;
    snprintf(full, sizeof full, "%s/proc/cpuinfo", DCC_VIRT_ROOT);
    FILE *f = fopen(full, "r");
    if (!f) return 0;
    while (!found && fgets(line, sizeof line, f)) {
        if (strncmp(line, "flags", 5) != 0) continue;
        for (char *p = strstr(line, "hypervisor"); p; p = strstr(p + 1, "hypervisor")) {
            char after = p[10];
            if ((p == line || p[-1] == ' ' || p[-1] == '\t') &&
                (after == ' ' || after == '\n' || after == '\0')) { found = 1; break; }
        }
        break;   /* the first CPU's flags are enough */
    }
    fclose(f);
    return found;
}

/* The VM's name from DMI, or NULL if the names are not a known VM's */
static inline const char *dcc_virt_dmi_name(void) {
    char sys_vendor[128], product[128], board_vendor[128], bios_vendor[128];
    dcc_virt_read_line("/sys/class/dmi/id/sys_vendor", sys_vendor, sizeof sys_vendor);
    dcc_virt_read_line("/sys/class/dmi/id/product_name", product, sizeof product);
    dcc_virt_read_line("/sys/class/dmi/id/board_vendor", board_vendor, sizeof board_vendor);
    dcc_virt_read_line("/sys/class/dmi/id/bios_vendor", bios_vendor, sizeof bios_vendor);

    static const struct { const char *match; const char *name; } known[] = {
        { "VirtualBox", "VirtualBox" }, { "innotek", "VirtualBox" },
        { "VMware", "VMware" },
        { "QEMU", "QEMU/KVM" }, { "KVM", "QEMU/KVM" }, { "Bochs", "QEMU/KVM" },
        { "Xen", "Xen" },
        { "Parallels", "Parallels" },
        { "Amazon EC2", "Amazon EC2" },
        { "Google Compute Engine", "Google Compute Engine" },
    };
    const char *fields[] = { sys_vendor, product, board_vendor, bios_vendor };
    for (size_t k = 0; k < sizeof known / sizeof known[0]; k++)
        for (size_t f = 0; f < sizeof fields / sizeof fields[0]; f++)
            if (dcc_virt_contains(fields[f], known[k].match)) return known[k].name;

    /* Hyper-V: Microsoft as vendor and "Virtual Machine" as product (a
     * Surface is Microsoft too, so the product decides) */
    if (dcc_virt_contains(sys_vendor, "Microsoft") && dcc_virt_contains(product, "Virtual Machine")) return "Hyper-V";
    return NULL;
}

/* 1 in a virtual machine, with its name in name ("unknown hypervisor" if
 * only the CPU flag tells); 0 on real hardware. Checked once per process. */
static inline int dcc_virt_detect(char *name, size_t size) {
    static int done = 0, is_vm = 0;
    static char vm_name[64];
    if (!done) {
        const char *dmi = dcc_virt_dmi_name();
        if (dmi) { is_vm = 1; snprintf(vm_name, sizeof vm_name, "%s", dmi); }
        else if (dcc_virt_cpu_flag()) { is_vm = 1; snprintf(vm_name, sizeof vm_name, "unknown hypervisor"); }
        done = 1;
    }
    if (name && size) snprintf(name, size, "%s", is_vm ? vm_name : "");
    return is_vm;
}

#endif /* DCC_VIRT_H */
