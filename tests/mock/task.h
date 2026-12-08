#ifndef MOCK_TASK_H
#define MOCK_TASK_H
void mock_enter_critical(void);
void mock_exit_critical(void);
#define taskENTER_CRITICAL() mock_enter_critical()
#define taskEXIT_CRITICAL() mock_exit_critical()
#endif
