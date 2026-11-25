#ifndef BRIDGE_ACTION_QUEUE_H
#define BRIDGE_ACTION_QUEUE_H

/* T3.9 动作队列（只承载 0/1/2；防息屏锁由状态机同步释放，禁止入队） */
enum {
    AQ_OPEN_KEYBOARD = 0,
    AQ_SET_VOLUME = 1,
    AQ_SET_BRIGHTNESS = 2
};

int  aq_push(int kind, const char *payload_json);
int  aq_pop(char *out_json, int cap); /* 1 取到；0 空；-1 参数错 */
void aq_clear(void);
int  aq_size(void);

#endif /* BRIDGE_ACTION_QUEUE_H */
