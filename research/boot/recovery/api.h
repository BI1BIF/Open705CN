typedef struct {
    unsigned (*open)(const char *);
    int (*read)(void *,unsigned);
    int (*close)(void);
    void (*progress)(unsigned,unsigned);
} Api31;
