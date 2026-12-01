#pragma once
#include <ESPAsyncWebServer.h>

// /api/nocode/objects         GET    — список объектов
// /api/nocode/objects/add     POST   — добавить объект (JSON)
// /api/nocode/objects/delete  POST   — удалить {id}
// /api/nocode/variables       GET    — все текущие значения
// /api/nocode/variables/set   POST   — setGlobalFloat/Bool
// /api/nocode/variables/refresh POST — внеочередной опрос объектов (без тела)
// /api/nocode/tasks           GET    — список задач
// /api/nocode/tasks           POST   — создать задачу
// /api/nocode/tasks/delete    POST   — удалить {id}
// /api/nocode/tasks/update    POST   — обновить параметры
// /api/nocode/program         GET?id=— программа задачи
// /api/nocode/program         POST   — сохранить программу задачи
// /api/nocode/state           GET?id=— snapshot переменных/таймеров
// /api/nocode/preset/load     POST   — загрузить пресет (objects+tasks)
// /api/nocode/presets         GET    — список доступных пресетов
// /api/nocode/object-types    GET    — зарегистрированные типы

namespace ObjectsAPI {
    void registerRoutes(AsyncWebServer& server);
}
