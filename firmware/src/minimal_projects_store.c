/* SPDX-License-Identifier: GPL-3.0-only */
/* 26 sectors after the user presets (hal/fm1_flash.h): two directories, 24 data blocks. 0xFB000 is skipped. */
#define PROJECT_SECTORS 26u
#define PROJECT_BLOCKS (PROJECT_SECTORS - 2u)
#define PROJECT_BYTES (PROJECT_SECTORS * ST_SECTOR)   /* also in the directory header: another layout's directory is not ours */
#define PROJECT_PARTS 14u   /* a full song: MINI_STORE_MAX_BYTES in 4 KiB blocks */
#define PROJECT_MAGIC 0x31524A50u
typedef struct {
    uint32_t id, size, crc, version;
    char name[MINI_PROJECT_NAME];
    uint8_t block[PROJECT_PARTS], count;
} project_entry_t;
typedef struct {
    uint32_t owned[2], next_id;
    project_entry_t entry[PROJECT_BLOCKS];
} project_directory_t;
_Static_assert(PROJECT_BYTES == 104u * 1024u && PROJECT_BLOCKS <= 32u, "named-save budget includes both directories");
_Static_assert(MINI_STORE_MAX_BYTES <= PROJECT_PARTS * ST_SECTOR, "directory extent covers every full-size song");
_Static_assert(sizeof(project_directory_t) <= sizeof main_scratch.st, "directory uses main-loop scratch, not a second song buffer");
#define project_dir (*(project_directory_t *)(void *)main_scratch.st)
static int project_copy = -1;
static uint32_t project_generation;
static uint32_t project_sector(uint32_t i)
{
    return i < 23u ? 0xE4000u + i*ST_SECTOR : 0xFC000u + (i-23u)*ST_SECTOR;
}
static int project_erased(uint32_t off)
{
    uint8_t b[256];
    for(uint32_t i=0;i<ST_SECTOR;i+=sizeof b) {
        if(st_read(off+i,b,sizeof b))return -1;
        for(uint32_t j=0;j<sizeof b;j++)if(b[j]!=255u)return 0;
        fm1_wdt_feed();
    }
    return 1;
}
static int project_directory_valid(uint32_t copy,mini_header_t *h)
{
    uint8_t b[256];uint32_t crc=0xFFFFFFFFu,base=project_sector(copy);
    if(st_read(base,h,sizeof *h))return -1;
    if(h->magic!=PROJECT_MAGIC||h->version!=1u||h->size!=sizeof(project_directory_t)||
       h->reserved[0]!=PROJECT_BYTES||h->hcrc!=st_crc32(h,sizeof *h-4u))return 0;
    for(uint32_t i=0;i<h->size;i+=sizeof b) {
        uint32_t n=h->size-i;if(n>sizeof b)n=sizeof b;
        if(st_read(base+MINI_PAYLOAD+i,b,n))return -1;
        crc=st_crc_update(crc,b,n);
    }
    return ~crc==h->crc;
}
static int project_directory_shape(void)
{
    uint32_t used[2]={0,0};
    if(project_dir.owned[1] || (PROJECT_BLOCKS<32u && project_dir.owned[0] >> PROJECT_BLOCKS))return -1;
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++) {
        project_entry_t *e=&project_dir.entry[i];if(!e->id)continue;
        if(!mini_store_format(e->version,e->size)||!e->name[0]||e->name[MINI_PROJECT_NAME-1u]||e->count>PROJECT_PARTS||
           e->count!=(e->size+ST_SECTOR-1u)/ST_SECTOR)return -1;
        for(uint32_t j=0;j<MINI_PROJECT_NAME-1u&&e->name[j];j++)if((uint8_t)e->name[j]<32u||(uint8_t)e->name[j]>126u)return -1;
        for(uint32_t j=0;j<i;j++)if(project_dir.entry[j].id==e->id||
            (project_dir.entry[j].id&&str_eq(project_dir.entry[j].name,e->name)))return -1;
        for(uint32_t j=0;j<e->count;j++) {
            uint32_t k=e->block[j];if(k>=PROJECT_BLOCKS)return -1;
            uint32_t bit=1u<<(k%32u),word=k/32u;
            if((used[word]&bit)||!(project_dir.owned[word]&bit))return -1;
            used[word]|=bit;
        }
    }
    return 0;
}
static int project_open(void)
{
    mini_header_t h[2];int valid[2]={project_directory_valid(0,&h[0]),project_directory_valid(1,&h[1])};
    if(valid[0]<0||valid[1]<0)return -1;
    uint32_t first=valid[1]&&(!valid[0]||mini_generation_after(h[1].seq,h[0].seq))?1u:0u;
    for(uint32_t i=0;i<2u;i++) {
        uint32_t copy=first^i;if(!valid[copy])continue;
        if(st_read(project_sector(copy)+MINI_PAYLOAD,&project_dir,sizeof project_dir))return -1;
        if(!project_directory_shape()) {
            project_copy=(int)copy;project_generation=h[copy].seq;return 0;
        }
    }
    project_copy=-1;project_generation=0;
    /* No trusted survivor: ambiguous first-claim bytes remain protected. */
    int blank0=project_erased(project_sector(0)),blank1=project_erased(project_sector(1));
    if(blank0<0||blank1<0)return -1;
    if(!blank0||!blank1)return -2;
    memset(&project_dir,0,sizeof project_dir);project_dir.next_id=1;return 0;
}
static int project_commit(void)
{
    mini_project_invalidate();
    uint32_t copy=project_copy==0?1u:0u,base=project_sector(copy),magic;
    mini_header_t old;
    if(project_copy<0) {
        if(project_erased(project_sector(0))!=1||project_erased(project_sector(1))!=1)return -2;
    } else if(project_directory_valid((uint32_t)project_copy,&old)!=1||old.seq!=project_generation)return -1;
    if(st_read(base,&magic,sizeof magic)||magic==0x504D5346u)return -2;
    fm1_wdt_feed();
    if(project_directory_shape()||st_erase(base))return -1;
    uint8_t actual[256];
    for(uint32_t i=0;i<sizeof project_dir;i+=sizeof actual) {
        uint32_t n=sizeof project_dir-i;if(n>sizeof actual)n=sizeof actual;
        const uint8_t *data=(const uint8_t *)&project_dir+i;
        if(st_prog(base+MINI_PAYLOAD+i,data,n)||st_read(base+MINI_PAYLOAD+i,actual,n)||memcmp(actual,data,n))return -1;
        fm1_wdt_feed();
    }
    mini_header_t h={0};h.magic=PROJECT_MAGIC;h.version=1;h.size=sizeof project_dir;
    h.seq=project_generation+1u;h.crc=st_crc32(&project_dir,sizeof project_dir);h.reserved[0]=PROJECT_BYTES;
    h.hcrc=st_crc32(&h,sizeof h-4u);
    if(st_prog(base,&h,sizeof h)||project_directory_valid(copy,&old)!=1)return -1;
    project_copy=(int)copy;project_generation=h.seq;return 0;
}
static int project_index(uint32_t id)
{
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++)if(project_dir.entry[i].id==id)return (int)i;
    return -1;
}
static void project_number(char *s,uint32_t id)
{
    char reverse[10];uint32_t n=0;
    do {reverse[n++]=(char)('0'+id%10u);id/=10u;}while(id);
    while(n<3u)reverse[n++]='0';
    for(uint32_t i=0;i<n;i++)s[i]=reverse[n-1u-i];s[n]=0;
}
static int project_free(uint8_t *blocks)
{
    uint32_t used[2]={0,0},n=0;
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++) {
        project_entry_t *e=&project_dir.entry[i];if(!e->id)continue;
        for(uint32_t j=0;j<e->count;j++)used[e->block[j]/32u]|=1u<<(e->block[j]%32u);
    }
    for(uint32_t i=0;i<PROJECT_BLOCKS;i++) {
        uint32_t bit=1u<<(i%32u),word=i/32u;
        if(!(used[word]&bit)&&((project_dir.owned[word]&bit)||project_erased(project_sector(i+2u))==1))blocks[n++]=(uint8_t)i;
    }
    return (int)n;
}
static int project_read_entry(const project_entry_t *e,uint32_t off,void *dst,uint32_t n)
{
    uint8_t *p=dst;
    if(off>e->size||n>e->size-off)return -1;
    while(n) {
        uint32_t in=off%ST_SECTOR,k=ST_SECTOR-in;if(k>n)k=n;
        if(off/ST_SECTOR>=e->count||st_read(project_sector(e->block[off/ST_SECTOR]+2u)+in,p,k))return -1;
        p+=k;off+=k;n-=k;
    }
    return 0;
}
static int project_entry_valid(const project_entry_t *e)
{
    uint8_t b[256];uint32_t crc=0xFFFFFFFFu;
    for(uint32_t i=0;i<e->size;i+=sizeof b) {
        uint32_t n=e->size-i;if(n>sizeof b)n=sizeof b;
        if(project_read_entry(e,i,b,n))return 0;
        crc=st_crc_update(crc,b,n);fm1_wdt_feed();
    }
    return ~crc==e->crc;
}
/* A new entry takes the caller's (validated, unique) name, or the next free number. */
static int project_write_named(uint32_t id,const char *name)
{
    mini_project_invalidate();
    int rc=project_open();if(rc)return rc;
    int slot=project_index(id);if(!id)slot=project_index(0);
    if(slot<0)return -3;
    project_entry_t e={0};if(id)e=project_dir.entry[slot];
    if(!id&&name) {
        if(!project_dir.next_id)return -3;
        e.id=project_dir.next_id++;str_cpy(e.name,name,MINI_PROJECT_NAME);
    } else if(!id) {
        do {
            if(!project_dir.next_id)return -3;
            e.id=project_dir.next_id++;project_number(e.name,e.id);
            uint32_t i;for(i=0;i<PROJECT_BLOCKS;i++)if(project_dir.entry[i].id&&str_eq(e.name,project_dir.entry[i].name))break;
            if(i==PROJECT_BLOCKS)break;
        }while(1);
    }
    uint32_t count;e.size=mini_store_size(&count);e.version=MINI_STORE_VERSION;if(!e.size)return -1;
    e.count=(uint8_t)((e.size+ST_SECTOR-1u)/ST_SECTOR);
    uint8_t free_blocks[PROJECT_BLOCKS];if(project_free(free_blocks)<e.count)return -3;
    int claim=project_copy<0;
    for(uint32_t i=0;i<e.count;i++) {
        uint32_t k=free_blocks[i],bit=1u<<(k%32u);e.block[i]=(uint8_t)k;
        if(!(project_dir.owned[k/32u]&bit))claim=1;
        project_dir.owned[k/32u]|=bit;
    }
    /* Durable ownership is published before any data erase/program begins. */
    if(claim&&(rc=project_commit()))return rc;
    for(uint32_t i=0;i<e.count;i++) {
        fm1_wdt_feed();if(st_erase(project_sector(e.block[i]+2u)))return -1;
    }
    mini_store_encoder_t encoder={.count=count};uint8_t b[256],actual[256];uint32_t crc=0xFFFFFFFFu;
    for(uint32_t i=0;i<e.size;i+=sizeof b) {
        uint32_t n=e.size-i;if(n>sizeof b)n=sizeof b;
        mini_store_block(b,i,n,&encoder);crc=st_crc_update(crc,b,n);
        uint32_t off=project_sector(e.block[i/ST_SECTOR]+2u)+i%ST_SECTOR;
        if(st_prog(off,b,n)||st_read(off,actual,n)||memcmp(actual,b,n))return -1;
        fm1_wdt_feed();
    }
    e.crc=~crc;if(!project_entry_valid(&e))return -1;
    project_dir.entry[slot]=e;if((rc=project_commit()))return rc;
    mini_project_id=e.id;return 0;
}
static int project_write(uint32_t id) { return project_write_named(id,0); }
/* The number an unnamed SAVE would take next: the default offered by the name editor. */
static int project_next_name(char *name)
{
    int rc=project_open();if(rc)return rc;
    for(uint32_t id=project_dir.next_id;id;id++) {
        project_number(name,id);
        uint32_t i;for(i=0;i<PROJECT_BLOCKS;i++)if(project_dir.entry[i].id&&str_eq(name,project_dir.entry[i].name))break;
        if(i==PROJECT_BLOCKS)return 0;
    }
    return -3;
}
