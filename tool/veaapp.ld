/* VeaOS executable linker script.
 * VXE-specific output sections will be added here.
 */
SECTIONS
{
    .vxe_placeholder :
    {
        PROVIDE(__vea_vxe_linker_anchor = .);
    }
}
INSERT AFTER .rodata;
