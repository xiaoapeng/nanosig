/* Module table adapted from eventhub_os src/eh.lds (MIT, xiaoapeng). */
SECTIONS
{
    .ns_init_fini_array :
    {
        . = ALIGN(8);
        PROVIDE_HIDDEN (__start_ns_init_fini_array = .);
        KEEP (*(SORT(.ns_init_fini_array.*)));
        PROVIDE_HIDDEN (__end_ns_init_fini_array = .);
    }
}
INSERT AFTER .text;
