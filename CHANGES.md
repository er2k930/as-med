# Слияние изменений

Основа: as-med-develop(2).zip. Из адаптированной версии Никиты перенесены изменения src/window.cpp и src/window.hpp (очистка CSV, ручной ввод точек, удаление слоя, расширенная история, пустое поле свойства). Исходные core, storage, modeling_service, plot, comparison, CMake и tests сохранены из develop.

Точность spin() в диапазоне расчёта НЕ сокращена: rangeA=spin(100), rangeB=spin(300), по умолчанию 8 знаков после запятой.
