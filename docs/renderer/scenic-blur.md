# Desenfoque escénico en Rockport

Las referencias muestran edificios lejanos junto a coches, vallas, señales y barreras cercanas. El enfoque se calcula en unidades de profundidad de la cámara. Su zona nítida cubre el tramo de conducción inmediato y se amplía para las cámaras de campo visual más abierto.

| Método estudiado | Aplicación a la vista de conducción |
| --- | --- |
| Disco de apertura | Los pares de muestras opuestas se distribuyen en espiral. La GPU ajusta el número de pares entre 3 y 9, 14 o 21 según el modo y la distancia. |
| Capas de profundidad | La distancia inversa limita la mezcla entre superficies y protege las siluetas cercanas. El horizonte conserva el desenfoque hasta el plano lejano. |
| Modelo de lente delgada | La relación inversa con la distancia da una curva progresiva. Una zona de enfoque más amplia y un límite de radio protegen la lectura de la ruta durante la conducción. |

Las fuentes comparan la recolección en pantalla, la separación por capas y las aperturas de lente. FidelityFX emplea reducción bilateral y recolección por anillos. La implementación de Rockport adopta esos principios en shaders propios para DirectX 9. [GPU Gems 1, capítulo 23](https://developer.nvidia.com/gpugems/gpugems/part-iv-image-processing/chapter-23-depth-field-survey-techniques) · [GPU Gems 3, capítulo 28](https://developer.nvidia.com/gpugems/gpugems3/part-iv-image-effects/chapter-28-practical-post-process-depth-field) · [FidelityFX Depth of Field](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/depth-of-field/) · [McIntosh, Riecke y DiPaola](https://doi.org/10.1111/j.1467-8659.2012.02097.x)

## Integración con el motor

El selector vive en **Vídeo → Avanzado → Efectos avanzados**. **Suave** limita el radio a 4 píxeles a 1080p. **Adaptativo** lo amplía a 6 y **Cinematográfico** a 8. El radio se escala según la altura de cada vista. La zona enfocada sale antes del muestreo del disco. Una única pasada trabaja a resolución completa sobre una copia del color. Conserva el alfa del destino.

El juego comparte la profundidad de cámara entre el desenfoque escénico, el desenfoque de movimiento y la oclusión ambiental. Una superficie sin profundidad propia hereda la del fondo. Si la profundidad vale 1, tanto las montañas como el cielo se consideran fondo lejano y se pueden suavizar juntos. El efecto se aplica después de la oclusión y antes de las ópticas, el retrovisor y el HUD. Cada cámara limita las muestras a su propia vista. La opción solo se ofrece con profundidad legible en Direct3D 9.

## Oclusión y color

SSAO, GTAO, HBAO DX9 y Adaptive AO DX9 usan el dispositivo de la cámara y la reconstrucción bilateral. HBAO DX9 calcula el máximo de elevación en ocho direcciones. Adaptive AO DX9 toma ocho muestras y añade dieciséis cuando detecta oclusión. Son implementaciones propias. Las opciones HBAO+ y CACAO conservan las bibliotecas de los fabricantes y su conexión a Direct3D 11. En Direct3D 12, las dos preferencias nuevas se corresponden con HBAO+ y CACAO.

Con World360, filtros activos y el perfil Original, el compositor conserva un 92 % de la crominancia respecto a la luminancia del color recibido. El ajuste precede a la dispersión óptica y deja intactos Neo Grave y Mr. Real.

## Verificación

`optics/test_scenic_blur.cpp` prueba tres vistas, con y sin MSAA 4×, incluido el aislamiento de la cámara. En Radeon 760M y RTX 5050 el contraste del patrón de 105 niveles quedó en 51 a 270 m y 9 a 2600, 4800 y 8000 m, así como con profundidad de fondo. El poste en primer plano conservó su color. El contacto de la oclusión se comprobó por separado en un escalón y una ranura de un píxel.

El ensayo combinado repite HBAO DX9, disco adaptativo, corrección de color y bloom sobre una escena sintética de 1920 × 1200. La mediana de tres series de 24 fotogramas fue de 1,126 ms en RTX 5050 y 3,914 ms en Radeon 760M. El ensayo excluye el dibujo de la ciudad, la resolución de profundidad MSAA, el movimiento y la presentación. Para comprobar la ruta en una partida, buscar `native9=1`, `GPU aperture disk with far plane` y `world360_chroma=0.92` en la sesión más reciente de `%TEMP%\NFSMW-graphics.log`.
