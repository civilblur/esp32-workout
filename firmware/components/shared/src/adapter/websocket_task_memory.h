// Copied from esp32-music-display components/home_assistant/src/adapter/websocket_task_memory.h at a4cb6b61; changed: comment
#pragma once

// Included by the compiler before esp_websocket_client's own sources (the top CMakeLists.txt, -include; nothing here
// includes it): the component has no option for where its task's stack lives, so its two FreeRTOS calls go to the
// WithCaps ones here. The stack (8 KB, EspWsClient) is in PSRAM then, not the chip's RAM. Safe there: the task never
// writes flash. C, as the component.

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

static inline BaseType_t start_websocket_task(TaskFunction_t run, const char* name, uint32_t stack_bytes, void* arg,
                                              UBaseType_t priority, TaskHandle_t* handle, BaseType_t core) {
  return xTaskCreatePinnedToCoreWithCaps(run, name, stack_bytes, arg, priority, handle, core,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// The client's task ends itself. vTaskDeleteWithCaps then starts a small task to free the stack and aborts when that
// one can't be made: wait for the room instead.
static inline void stop_websocket_task(TaskHandle_t task) {
  const size_t room_bytes = configMINIMAL_STACK_SIZE + sizeof(StaticTask_t) + 128;
  void* room = NULL;
  while ((room = heap_caps_malloc(room_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)) == NULL) {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  heap_caps_free(room);
  vTaskDeleteWithCaps(task);
}

#define xTaskCreatePinnedToCore start_websocket_task
#define vTaskDelete stop_websocket_task
