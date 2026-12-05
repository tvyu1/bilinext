#ifndef BRIDGE_ACTION_QUEUE_H
#define BRIDGE_ACTION_QUEUE_H

/* T3.9 动作队列：0=键盘 1=音量 2=亮度 3=防息屏常亮（HIDE/DESTROY 另由前端同步兜底释放） */
enum {
    AQ_OPEN_KEYBOARD = 0,
    AQ_SET_VOLUME = 1,
    AQ_SET_BRIGHTNESS = 2,
    AQ_KEEP_SCREEN = 3
};

int  aq_push(int kind, const char *payload_json);
int  aq_pop(char *out_json, int cap); /* 1 取到；0 空；-1 参数错 */
void aq_clear(void);
int  aq_size(void);

#endif /* BRIDGE_ACTION_QUEUE_H */
