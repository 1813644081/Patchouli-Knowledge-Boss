/* Build 25480438. Both rc.32 private directories had 27 active rows.
 * Retain only matching mod names and occupied rows, never a process dump. */
static void body_directory(HfHealth *h)
{
    static const uint32_t keys[27][6]={
        {0x8c5570c9u,0x8c5570c9u},
        {0x720695e9u,0x37ef0820u,0x4b9e7b38u},
        {0xc634e8beu,0x1620b2ceu,0x31e34dacu},
        {0x34a239e3u,0x03752c98u,0x1ca2cd66u},
        {0xe5984bd8u,0x8fd2dfecu,0x00299bfbu,0x21f90105u},
        {0xac4fc34du,0x227d089du,0x176677a1u,0x3ac8154au},
        {0x66738fc8u,0x70f8a04bu},
        {0xdbd4ccf3u,0xb9ad45f9u},
        {0x36401148u,0x41ead984u},
        {0x438d4f8du,0xef9f15a7u},
        {0x883a865du,0x4d5ea652u,0x80c29b0eu},
        {0xb42e50a8u,0x4eb6d074u},
        {0x4d089c12u,0x2432adffu},
        {0x13d6ec3eu,0x8de24f59u},
        {0x964546a2u,0xe07da4fdu},
        {0x964546a2u,0x981d9e0bu},
        {0x886011e7u,0x052dd807u,0x6e7ba67cu},
        {0x50fa4952u,0x0dc727f3u,0x096bed59u},
        {0x4854702au,0x9d972e0fu},
        {0x1260d265u,0xdba7048du},
        {0x9e3bffacu,0x453367b0u,0xb7c6a1bdu},
        {0x2db9f159u,0xe4101db3u,0x3e732594u},
        {0x2056f8c1u,0xf8516946u,0x1c6fb424u},
        {0x7401a180u,0xa3e171bbu,0x2fa870e5u},
        {0xa82bb02bu,0x6abb4949u},
        {0xb898e6bdu,0x863a365cu},
        {0x47344b93u,0x4e862c65u},
    };
    for(unsigned i=0;i<27;++i) {
        uint8_t *row=(uint8_t *)h+0x208+0x228*i;
        memcpy(row+0x60,keys[i],4);
        memcpy(row+0x1c8,keys[i]+1,20);
    }
}
/* Independent oracle: stop at a zero zone ID, and at a zero key per row. */
static void *lookup_directory(void *record,uint32_t node)
{
    for(unsigned z=0;z<38;++z) {
        uint8_t *row=(uint8_t *)record+0x208+0x228*z;
        uint32_t key;memcpy(&key,row+0x60,4);
        if (!key) break;
        for(unsigned k=0;k<24;++k) {
            memcpy(&key,row+0x1c8+4*k,4);
            if (!key) break;
            if (key==node) return row;
        }
    }
    return (uint8_t *)record+0x40;
}
