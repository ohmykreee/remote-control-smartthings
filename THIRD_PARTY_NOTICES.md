# 第三方组件

| 组件 | 版本 | 许可 | 来源 |
|---|---|---|---|
| LVGL | 9.4.0 | MIT | https://github.com/lvgl/lvgl |
| ESP-IDF | 5.5.1 | Apache-2.0 | https://github.com/espressif/esp-idf |
| esp_websocket_client | ^1.3.0 | Apache-2.0 | https://components.espressif.com |
| Lucide Icons | main | ISC | https://github.com/lucide-icons/lucide |
| Montserrat | variable | SIL OFL 1.1 | https://github.com/google/fonts |
| Noto Sans SC | variable | SIL OFL 1.1 | https://github.com/google/fonts |

`firmware/components/lvgl` 是 LVGL 9.4.0 的上游源码（保留原许可），
`firmware/main/assets/` 下的图标与字体由 `tools/` 中的脚本从上述开源资源生成，
生成物仅包含本项目界面用到的字形（GB2312 一级字库 + 标点）。

图标经 Lucide 的 stroke 参数调整为更粗的描边，除此之外未改动图形语义。
