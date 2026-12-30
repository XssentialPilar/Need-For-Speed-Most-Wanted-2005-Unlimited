# Unlimited Manager 1.1.2

Para actualizar **solo el núcleo** de una instalación oficial 1.1.0 o 1.1.1, usa `Unlimited Core Update 1.1.2.exe`. El parche verifica la DLL anterior, guarda una copia `d3d9.<huella>.bak` junto a ella y sustituye únicamente `d3d9.dll`. No requiere ZIP. Si la DLL no coincide con una versión admitida, el parche se detiene.

Para instalar desde cero o añadir recursos, usa **Unlimited Manager 1.1.2.exe**. La distribución anterior de Full conserva sus archivos y su versión.

**Dirección en pantalla dividida.** La versión 1.1.1 enviaba el giro máximo en la primera lectura digital. En 1.1.2, una pulsación de teclado o de dos botones digitales asignados a la dirección empieza al 18 % y llega al 100 % al mantenerla 160 ms. Soltar cancela la entrada inmediatamente y cambiar de sentido reinicia la curva. Los sticks conservan su recorrido analógico. El cambio se aplica a la entrada de cada jugador, sin alterar los valores de dirección, agarre, suspensión ni mejoras del coche.

1. Cierra el juego. Selecciona la carpeta de Most Wanted 2005 para PC 1.3 que contiene `speed.exe`.
2. Deja los ZIP sin extraer junto al Manager, con sus nombres originales, o selecciona uno con **Examinar**. No hay que descargar ambos.
3. Elige una de las tres opciones y revisa el resumen. La selección inicial es **Solo esenciales**, incluso con ambos ZIP presentes. Un ZIP inválido se rechaza antes de instalarlo.
4. Espera a que terminen la comprobación, la copia y la verificación final. Los archivos de juego sustituidos se respaldan en `UnlimitedCommunity\BeforeUnlimited`.

## Distribución de recursos

| Componente | Solo esenciales | Pure 360 Package | Xtreme Package |
| --- | --- | --- | --- |
| Núcleo, compatibilidad, pantalla dividida, controles, DISCX, oclusión e iluminación | Manager | Manager | Manager |
| 722 texturas de consola, 5 escenarios interiores, 4 perfiles de shaders, Xenon y atributos visuales | Sí | Sí | Sí |
| Pista de consola | Se obtiene del archivo PC compatible | Completa | Completa |
| 87 sonidos de motor | Sí | Sí | Sí |
| Banco de música EA TRAX de consola | — | Sí | Sí |
| 209 archivos de vehículos remasterizados | — | Sí | Sí |
| Asfalto de consola, 42 mapas de hasta 2048 px | En el banco Xbox | En el banco Xbox | En el banco Xbox |
| Vídeos VP6, 32 escenas y 69 destinos por idioma | — | Sí | Sí |
| Interfaz HD, 295 archivos | — | Sí | Sí |
| Banco remasterizado de 921 texturas y asfalto 4K/8K | — | — | Sí |
| Vídeos 4K HEVC sincronizados con VP6 | — | — | Sí |

**Pure 360 Package** contiene 748 rutas de destino. **Xtreme Package** contiene esas mismas rutas, con los mismos archivos, más 69 vídeos HEVC localizados y los bancos de texturas y asfalto remasterizados. No necesitas Pure para instalar Xtreme.

La interfaz compartida proviene de [Upscaled HUD](../../docs/CREDITS.md). Son 268 archivos de minimapas en TRACKS, 25 archivos en GLOBAL, uno de menús en FRONTEND y uno de idioma en LANGUAGES. El [catálogo de la interfaz](../upscaled-hud-checksums.tsv) identifica cada destino y las huellas de sus variantes original y HD.

Las [texturas Xbox 360](../../docs/xbox-360-integration.md) se identifican por separado. El banco contiene 378 identificadores del mundo, 293 de interiores y 51 de efectos. De esas 722 texturas, 134 miden 2048 píxeles en su lado mayor, 86 miden 1024 y 502 tienen dimensiones menores. Los 42 mapas de asfalto ya están incluidos en el grupo de 2048.

El inventario de consola corresponde a las conversiones disponibles en Unlimited. Los VP6 conservan el audio localizado para PC. Solo se instalan las escenas que tengan una entrada correspondiente en `MOVIES`. Los archivos compartidos entre idiomas se guardan una vez dentro de cada ZIP. Los decodificadores, módulos de renderizado y demás binarios los proporciona el Manager. Los ZIP contienen datos y un inventario sin número de versión.

**En instalaciones nuevas**, Pure y Xtreme activan los efectos y la pista Xbox 360 en DirectX 9. Pure selecciona calidad Alta (2048 px) y Xtreme Ultra (8192 px). Si una carrera no carga con la pista alternativa, cambia `X360Track=0` en la sección `[Graphics]` de `NFSMW-Unlimited.ini` y reinicia. La pista PC permanece disponible.

**En instalaciones existentes**, el Manager conserva el INI. Comprueba efectos Xbox 360, calidad de texturas y pista en los ajustes si estaban desactivados. Pure evita cargar las carreteras remasterizadas y el vídeo HEVC que pudiera quedar de Standard. Una carpeta con el banco 8K de Full o Xtreme requiere otra copia del juego para instalar Pure. Los esenciales no desinstalan contenido anterior. Si hay archivos modificados, se conserva el bloque de HUD o de vehículos afectado, la pareja de vídeo o música correspondiente o el sonido individual.

## Mantenimiento

Para compilar desde la raíz, prepara una [DLL con los recursos de consola y HEVC](../../docs/build.md) y proporciona una referencia limpia 1.1.0, el delta validado, la instalación Full con su catálogo de escenas y el juego PC con sus vehículos originales.

```powershell
./installer/manager/build.ps1 -Runtime $dll -Reference $reference -TrackDelta $delta -Full $full -Stock $stock
./installer/manager/build.ps1 -Runtime $dll -ReuseResources
./installer/manager/build.ps1 -Runtime $dll -CoreOnly
```

La primera orden prepara los dos ZIP y el Manager. La segunda recompila el Manager con los catálogos y el contenido ya preparados. La tercera crea el parche pequeño en `dist/updates`. Usa solo la orden correspondiente al cambio. Si cambia un recurso, regenera los paquetes que lo usan y recompila el Manager con los nuevos catálogos. `packages.py --only pure` o `--only xtreme` limita la reconstrucción a un paquete. El Manager comprueba el tamaño y SHA-256 completo del ZIP antes de utilizar las posiciones de su catálogo interno. Una nueva edición de un ZIP necesita un catálogo compatible. No recomprimas los archivos.

La prueba completa requiere espacio adicional para la instalación temporal, los archivos intermedios y los respaldos. No inicia el juego.

```powershell
python -B tests/verify_manager.py dist/Unlimited-Manager dist/manager-work $stock $stockHud --run detection controls pure xtreme
python -B tests/verify_manager.py dist/Unlimited-Manager dist/manager-work $stock $stockHud --previous $dll110 $dll111
python -B tests/verify_installer_locales.py
```

Para pruebas desatendidas se admite un solo argumento `/PACKAGE=pure`, `/PACKAGE=xtreme` o `/PACKAGE="ruta completa del ZIP"`. Sin argumento se instalan los esenciales.
