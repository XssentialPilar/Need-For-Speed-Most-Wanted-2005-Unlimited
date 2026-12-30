# Visibilidad y sombras en Rockport

El renderizador D3D9 usa tres regiones de una textura R32F con profundidad D24X8. Cubren 112, 448 y 1344 metros de ancho. El lado de cada región es de 512, 768, 1024 o 1280 píxeles según el ajuste clásico de sombras y el perfil de rendimiento. Con el ajuste clásico en cero se conserva la oclusión estructural a 512 píxeles. Las sombras clásicas de contacto siguen la opción del juego.

## Cómo se integra

El generador extrae cubiertas opacas, paredes, accesos al canal y mallas de sombra de la pista. Conserva la posición de los vértices en coma flotante y omite cristales, luces y superficies descartadas por los filtros de orientación. El informe `coverage.json` indica los nombres incluidos y las instancias omitidas. Una instancia omitida puede corresponder a un suelo, un cristal o un panorama. El paquete cubre los modelos seleccionados de la pista.

La cámara se reconstruye a partir de las filas X, Y y W de la proyección en perspectiva. La fila Z sirve para comprobar la transformación. El centro de la cuadrícula de sombra se alinea a los texeles. La transición entre regiones se calcula con la posición actual de la cámara. El filtro interpola cuatro comparaciones con corrección de pendiente y un sesgo de 2,3 cm. Las cubiertas sin grosor proyectan por ambas caras. El resto de los materiales conserva el sentido de las caras que especifica el motor.

La selección de objetos proyectores incluye los que están fuera de pantalla y aún pueden producir una sombra visible. Los grupos seleccionados comparten un envío indexado por región si el dispositivo admite el búfer. Los grupos del mundo se combinan solo si comparten estado, malla, transformación y material, los índices son consecutivos y el efecto tiene una sola pasada. La cola conserva el orden original. La oclusión fina por material se atenúa entre 110 y 280 metros de profundidad. Las reflexiones del vehículo interpolan la visibilidad del cielo en los tres ejes.

El descarte por profundidad consulta doce rectángulos de la vista tras los primeros 96 grupos elegibles. Un grupo solo se omite si su volumen proyectado queda detrás del plano de prueba y todos los rectángulos que toca devuelven cero muestras visibles. El cambio de vista, de superficie o la limpieza del búfer invalidan las observaciones. La consulta se lee sin esperar a la GPU. Si no ahorra dibujos, se espacia durante 30 fotogramas. Las ramas de los tres programas auxiliares comprobados evitan evaluar las luces inactivas de los puestos 2 a 6. El primero comparte cálculos de la normal y la cámara. El envío de geometría sigue a cargo de la CPU.

## Diagnóstico

En la sección `[Graphics]` de `NFSMW-Unlimited.ini` se pueden aislar `WorldBatching=0`, `WorldDepthCulling=0` y `SolarOcclusion=0`. El último desactiva también las pruebas de visibilidad vinculadas a la proyección solar. Los tres están activos por defecto. El registro `%TEMP%\NFSMW-graphics.log` distingue el enlace de la cola (`World material visibility`) del primer lote efectivo (`World batching`), el primer descarte por profundidad (`World visibility`), el uso de luces auxiliares (`World lighting`) y la proyección sobre materiales (`Solar geometry: projected`).

## Verificación

`installer/stage_solar_occluders.py` recibe la carpeta del juego y un directorio de salida. `src/renderer/lighting/build_solar_receiver.py` recibe la ruta a fxc.exe y genera `solar_receiver.inc`. Para reproducir las pruebas se necesitan los programas de World360 extraídos de la instalación.

`lighting/test_solar_occlusion.cpp` recibe el archivo de geometría y la carpeta de shaders. Prueba el descarte parcial y completo, una unión de 5 cm durante 25 vistas, 720 giros, la cobertura a 46–590 m, un plano inclinado y 64 combinaciones de luces. Solo la prueba espera una señal de la GPU para comparar los resultados. `materials/test_material_occlusion.cpp --vertex-read` recibe los tres shaders grandes y verifica también la convención x86 de la cola. En modo `--repaved` comprueba materiales, reflejos y restauración de estado.

Referencias de Microsoft sobre [consultas D3D9](https://learn.microsoft.com/en-us/windows/win32/direct3d9/queries), [mapas de profundidad de sombras](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/common-techniques-to-improve-shadow-depth-maps) y [optimización del renderizado](https://learn.microsoft.com/en-us/windows/win32/direct3d9/performance-optimizations).

## Luz local sobre vehículos

Las cuatro técnicas compatibles de pintura con reflejo conservan la muestra difusa del material y la normal que exporta el juego en TEXCOORD4. La GPU calcula el aporte de las dos fuentes cercanas de mayor influencia. Proyecta la dirección reflejada hacia el segmento de cada tubo para que el brillo se desplace con la cámara. La máscara de oclusión del material atenúa esa contribución. Bajo techo se conserva el 72 % del mapa de entorno antes de aplicar la visibilidad ambiental del receptor. El término solar directo sigue dependiendo de la cubierta.

La selección consulta las 846 posiciones de luminarias de la pista verificada y los emisores locales que el motor entrega a la vista principal. Excluye los destellos reflejados y atenúa los faros a menos de 4,6 m para evitar que el coche se ilumine a sí mismo. La muestra de visibilidad usa el centro del vehículo elevado 65 cm y la geometría opaca del paquete solar. El cálculo de fuentes se reutiliza entre piezas cercanas del mismo fotograma. Se limita a 18 m de cada fuente y se desvanece entre 60 y 80 m de la cámara. El color de los tubos es una aproximación fría. Las fuentes dinámicas heredan el color de sus emisores.

Para regenerar el código de sombreado se usa `python src/renderer/lighting/build_vehicle_light.py <ruta-a-fxc>`. La prueba `lighting/test_solar_occlusion.cpp` comprueba la geometría de la pista y el cambio de brillo al variar el ángulo, el color de un emisor rojo, la estabilidad de la imagen, el alfa y la oclusión por material. En una partida, la primera aplicación de las constantes de iluminación local queda registrada como `Vehicle lighting: local diffuse and tube reflections bound to paint` en `%TEMP%\NFSMW-graphics.log`.
