# Oclusión ambiental por material en Direct3D 9

El ejecutable legacy busca `UnlimitedCommunity/MaterialOcclusion.bin` al arrancar. El archivo asocia cada mapa de visibilidad ambiental a la textura difusa o al par difusa/normal que utiliza el motor. En ambas versiones del archivo los mapas se cargan según se ven y usan las UV, el direccionamiento y la selección de mip del material. El valor blanco representa visibilidad ambiental completa.

El soporte cubre variantes verificadas de `world`, `worldnormalmap`, `worldreflect`, `car` y `carnormalmap`. En el mundo se atenúa la contribución ambiental. En vehículos se atenúa el reflejo del entorno, que está separado de la luz directa. Se conserva el shader original para materiales sin una máscara disponible y para las demás técnicas. Las variantes conviven con el filtro de sombras fraccionarias en los shaders probados.

Las cargas se realizan fuera del dibujo, con hasta dos máscaras por presentación. Las texturas sin uso reciente se liberan. El selector de oclusión dinámica sigue controlando la interacción entre objetos a partir de la profundidad de la escena.

El dibujo consulta el shader y las texturas que realmente están activos. Esto incluye los shaders que D3DX restaura con un bloque de estado y las llamadas con geometría en memoria de usuario. En carretera, el mapa de material se combina con la visibilidad solar en el mismo shader y atenúa el término ambiental y la reflexión indirecta de la variante reflectante.

## Preparar un paquete

`installer/bake_material_occlusion.py` acepta un manifiesto JSON con una entrada por ID de textura difusa. Cada entrada recibe un mapa de AO existente, un mapa de altura o un mapa de normales tangentes como fuente de relieve aproximado. Los mapas usan las UV originales del material. El catálogo base admite una máscara por difusa. El pase de pares puede añadir máscaras para cada normal usada con esa misma difusa.

```json
{
  "materials": [
    {"diffuse": "CARLOT_VENT1", "normal": "vent-normal.png", "green": "up", "radius": 24, "strength": 1.2},
    {"diffuse": "0x12345678", "height": "relief.png", "relief_texels": 3, "radius": 16},
    {"diffuse": "0x23456789", "ao": "authored-ao.png"}
  ]
}
```

```powershell
python installer/bake_material_occlusion.py materials.json MaterialOcclusion.bin --previews previews
```

Al preparar mapas repetibles se conservan los bordes periódicos. Para un mapa de relieve cuyos bordes deban fijarse, especifica `"wrap": false`. El paquete genera mapas de un canal con toda su cadena mip. Los datos originales de color quedan independientes. Se puede desactivar esta función en el arranque con `MaterialOcclusion=0` en la sección `[Graphics]` de `NFSMW-Unlimited.ini`.

El script `installer/stage_material_occlusion_catalog.py` amplía un manifiesto base a partir de los pares difuso/normal de la geometría de Rockport y de los coches. Lee las texturas comprimidas JDLZ de los coches, registra el origen de cada relación y deja fuera los IDs con normales incompatibles entre sí. Las zonas transparentes o con normales inválidas de un atlas conservan visibilidad plena. El asfalto y la carrocería que solo contienen detalle en color requieren mapas de relieve u oclusión preparados para esos materiales.

`installer/stage_material_cracks.py` amplía el paquete anterior con las superficies revisadas de Rockport. Busca surcos estrechos y conectados en los carriles, empalmes y aceras seleccionados. La oclusión se calcula a partir de su relieve, con protección para la pintura vial y las zonas claras del atlas. La comprobación de UV compara el contraste de las grietas en la textura remasterizada con copias desplazadas del mismo mapa. En materiales con una máscara existente, conserva el valor de visibilidad más bajo entre los dos mapas. El catálogo ampliado también incluye normales válidas de materiales reflectantes del mundo.

```powershell
python installer/stage_material_occlusion_catalog.py $game $oldCatalog $normalStage
python installer/stage_material_cracks.py $game $oldPack "$normalStage/catalog.json" $output
```

El paso de grietas usa Pillow, NumPy y OpenCV. Escribe `MaterialOcclusion.bin`, vistas previas por textura y el inventario `coverage.json`. La prueba de D3D9 acepta `--cracks` para verificar la carga de una máscara de asfalto, la huella localizada de la oclusión y el alfa del dibujo.

`installer/stage_material_occlusion_pairs.py` conserva los mapas del paquete base y recorre Rockport, los coches y las plataformas de los menús. Emite la versión 2 del paquete cuando encuentra pares válidos. Los shaders auditados que leen normales consultan el ID de la textura enlazada en el sampler 1. Las variantes sin normal conservan la máscara difusa cuando existe. Los shaders de carretera de alta calidad aplican el mapa al término ambiental y dejan la luz directa y el brillo especular sujetos a la visibilidad solar. El reflejo indirecto se combina con el mapa de material antes de aplicar la niebla. El inventario identifica las referencias sin una fuente válida y los IDs que todavía necesitan una máscara propia.

```powershell
python installer/stage_material_occlusion_pairs.py $game "$output/MaterialOcclusion.bin" $pairedOutput
```

`installer/stage_material_occlusion_relief.py` toma el inventario anterior y genera mapas de altura para las referencias revisadas sin normales aprovechables. Las recetas usan la textura difusa y delimitan las regiones de interés en las UV originales. Los tornillos, rejillas, juntas y marcos se procesan con escalas de relieve propias. Los rótulos impresos, la textura provisional y la tira de sombra quedan registrados como planos. El inventario final conserva el motivo de cada caso, el origen de la textura y la máscara aplicada. Las vistas previas incluyen el mapa de altura de 16 bits y el de visibilidad ambiental.

```powershell
python installer/stage_material_occlusion_relief.py $game "$pairedOutput/MaterialOcclusion.bin" "$pairedOutput/coverage.json" $reliefOutput
```

La prueba `materials/test_material_occlusion.cpp` utiliza bytecode del juego para verificar el término ambiental del mundo y el reflejo indirecto del coche. Comprueba la carga diferida de un guardarraíl y de un detalle del BMW M3 GTR E46 y conserva el término directo, los texeles neutros y el alpha.

El paquete opcional `RoadSurfaces.bin` contiene variantes de textura con tres perfiles de desgaste. Se genera con `installer/stage_road_variation.py` a partir de los bancos instalados y conserva las coordenadas UV, los niveles mip y el canal especular de las texturas difusas. El mismo proceso ajusta las normales compatibles y la visibilidad de los surcos reparados, respetando las asociaciones existentes de textura y material. El instalador acepta el paquete con `-RoadSurfacesPack` y el catálogo de oclusión correspondiente con `-MaterialOcclusionPack`.
