# Guía de estudio — Programa 10 / Docker CUEP

Preguntas y respuestas concretas para responder al profesor. Eje central: **Docker empaqueta dependencias**. Basada en `programs/program-10/backend.Dockerfile`, `frontend.Dockerfile`, `docker-compose.yml`, su `README.md` y `reports/programa-10/REPORT.md`.

---

### ¿Qué es Docker y qué problema resuelve en esta práctica?

Docker empaqueta una aplicación **junta con todo lo que necesita para correr**: runtime, librerías, configuración y código. El problema que resuelve aquí es la dependencia del entorno del host: en local el backend usa `.venv` y el frontend usa `node_modules`. Con las imágenes de esta práctica, **sin `.venv` ni `node_modules` en el host**, la API y la web levantan igual. No es "ejecutar un script en otra máquina": es llevar el entorno completo dentro de la imagen. Compose solo conecta esas imágenes, les da persistencia, orden de arranque y publica puertos.

### ¿Qué dependencias empaqueta exactamente la imagen del backend?

`FROM python:3.12-slim` + `pip install --no-cache-dir -r requirements.txt`, con versiones fijadas con `==` en `requirements.txt`:

- Servidor ASGI: `fastapi`, `uvicorn[standard]`.
- ORM/migraciones/driver: `sqlalchemy` 2 async, `alembic`, `asyncpg`.
- Validación/configuración: `pydantic` v2, `pydantic-settings`, `python-dotenv`.
- Seguridad/tokens/2FA: `python-jose[cryptography]`, `passlib[bcrypt]`, `bcrypt`, `slowapi`, `cryptography`, `pyotp`.
- HTTP/formularios/correo: `httpx`, `python-multipart`, `email-validator`.
- PDF/QR/imágenes/archivos: `reportlab`, `qrcode`, `pillow`, `openpyxl`, `jinja2`, `html2text`, `user-agents`, `geoip2`.
- Almacenamiento R2: `boto3`.
- Pruebas/lint: `pytest`, `pytest-asyncio`, `ruff`.

Además entran `alembic.ini`, `alembic/`, `app/`, `seeds/` (con plantillas JSON) y `scripts/`. No entra `.venv` ni `.env` del host.

### ¿Qué dependencias empaqueta exactamente la imagen del frontend?

`FROM node:20-alpine` + `npm ci` desde `package.json`/`package-lock.json` (Next 14.2.35, React ^18, Tailwind, shadcn, axios, React Query, zod, Playwright como devDependency, etc.) + `npm run build`. La imagen contiene `node_modules` instalado dentro de ella y el bundle de producción **`.next` ya compilado**. No entran el `node_modules` local, el `.next` anterior ni `.env.e2e`.

### ¿Qué empaqueta la imagen de la base de datos?

`postgres:16` (imagen oficial) trae el motor PostgreSQL y utilidades como `pg_isready`. Los datos se guardan en el volumen named `cuep_db_data`, fuera del contenedor.

### ¿Por qué se copia requirements.txt / package-lock.json ANTES que el resto del código?

Por **caché de capas**: Docker reconstruye una capa solo cuando cambia su entrada. Mientras `requirements.txt` no cambie, se reutiliza la capa costosa del `pip install` aunque se modifiquen los `.py`. Igual con `package.json`/`package-lock.json` y `npm ci`. Además da **reproducibilidad**: `requirements.txt` fija `==` y el lockfile fija el árbol JS completo, así que el mismo build produce las mismas librerías. Por eso no se usa `COPY . .`.

### ¿Por qué `npm ci` y no `npm install`? ¿Qué hace `pip --no-cache-dir`?

`npm ci` instala **exactamente** el árbol de `package-lock.json`, no reescribe el lockfile y falla si manifiesto y lock difieren; parte de cero cada build. `npm install` puede resolver versiones distintas y modificar el lockfile. `pip --no-cache-dir` evita guardar los `.whl` descargados en una capa intermedia: las librerías quedan instaladas, pero no se arrastran los archivos de descarga, manteniéndo la imagen limpia.

### ¿Por qué se instala con pip/npm dentro del build y no se copia del host?

1. Reproducibilidad (versiones fijadas en manifiestos).
2. Aislamiento: el contenedor no depende de lo que tenga el desarrollador.
3. Caché de capas por copiar los manifiestos primero.
4. Limpieza: `--no-cache-dir` y `npm ci` desde cero.

Los Dockerfiles copian rutas explícitas, no `COPY . .`, para que `.env` (secretos reales), `.venv`, `node_modules`, `.next` y `.env.e2e` del host no se conviertan en capas de la imagen. En un despliegue real se añadiría un `.dockerignore` en cada repo CUEP; aquí esos repos son solo lectura.

### ¿Qué hace cada directiva: FROM, WORKDIR, COPY, RUN, ARG, ENV, EXPOSE, CMD?

- `FROM`: imagen base sobre la que se construye todo (`python:3.12-slim`, `node:20-alpine`, `postgres:16` en Compose).
- `WORKDIR /app`: crea y fija el directorio de trabajo; las rutas relativas se resuelven ahí.
- `COPY`: introduce archivos del contexto de build en la imagen (primero manifiestos, luego código).
- `RUN`: ejecuta un comando en el build y guarda el resultado como capa (`pip install`, `npm ci`, `npm run build`).
- `ARG`: variable solo durante el build (`API_URL`), recibida desde `build.args` de Compose.
- `ENV`: variable de entorno persistente en la imagen (`PYTHONDONTWRITEBYTECODE`, `PYTHONUNBUFFERED`) o que exporta un `ARG` (`NEXT_PUBLIC_API_URL=$API_URL`).
- `EXPOSE`: **documenta** el puerto interno (2013, 2014); no lo publica en el host — eso lo hace `ports:` de Compose.
- `CMD`: proceso principal del contenedor; en backend encadena migración → semillas → Uvicorn; en frontend, `next start` en 2014.

### ¿Qué hace cada servicio del docker-compose?

- **`db`**: `postgres:16`, credenciales demo (`cuep` / `cuep_demo_password` / `cuep`), publica `${DB_PORT:-5434}:5432`, guarda datos en `cuep_db_data` y tiene healthcheck con `pg_isready`.
- **`backend`**: construye desde el contexto `/media/darkseid/DATA/Repos/cuep/backend` con el Dockerfile absoluto de este repo; usa `env_file` de `.env.example`, `environment` con valores demo ( DATABASE_URL hacia `db:5432`, URLs con `${FRONT_PORT}`, secretos marcados como `demo`/`cambiar`, `EMAIL_DEV_MODE=true`), publica `${BACK_PORT:-2013}:2013` y espera a `db` con `service_healthy`.
- **`frontend`**: construye desde `cuep/frontend` con su Dockerfile absoluto, recibe `build.args.API_URL`, publica `${FRONT_PORT:-2014}:2014` y depende de `backend` (forma corta → `service_started`).
- Los tres tienen `restart: unless-stopped`. `name: cuep-programa-10` prefija red (`cuep-programa-10_default`) y volumen (`cuep-programa-10_cuep_db_data`) para no mezclarse con otros proyectos.

### ¿Qué es el healthcheck `pg_isready`, el volumen `cuep_db_data`, `depends_on: service_healthy` y la red bridge?

- `pg_isready -U cuep -d cuep` viene incluido en `postgres:16`. Se ejecuta cada `5s`, `timeout: 5s`, `retries: 12`, `start_period: 10s`. Mientras falla, `db` está `starting`/`unhealthy`.
- `depends_on: db: condition: service_healthy` hace que el backend **no arranque hasta que la BD esté saludable**. Es vital porque su `CMD` ejecuta migraciones de inmediato: sin esto, Alembic podría conectarse a una BD aún no lista. `frontend` usa `depends_on` corto: arranca cuando el backend está iniciado.
- `cuep_db_data` es un volumen named montado en `/var/lib/postgresql/data`: sobrevive a `docker compose down` y solo se borra con `down --volumes`.
- Compose crea una **red bridge** por defecto (`cuep-programa-10_default`). Los servicios se resuelven por nombre (`db`, `backend`, `frontend`), por eso el backend usa `db:5432` en `DATABASE_URL`, **nunca `localhost`**.

### ¿Por qué los puertos por defecto son 2014, 2013 y 5434 y cómo se sobrescriben?

Porque en el host había puertos ocupados: `3000` (Next.js) y `5432` (Postgres), y además se observó `2014` escuchando al redactar. Los defaults evitan el conflicto sin editar archivos:

| Variable | Default | Mapeo |
|---|---|---|
| `FRONT_PORT` | 2014 | `2014:2014` |
| `BACK_PORT` | 2013 | `2013:2013` |
| `DB_PORT` | 5434 | `5434:5432` |

Sintaxis `${VAR:-default}`: si la variable existe se usa; si no, el default. Dentro de la red los puertos son fijos (`db:5432`, contenedor backend `2013`, contenedor frontend `2014`); las variables solo cambian el puerto publicado y las URLs incrustadas. Sobrescritura:

```bash
FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build
curl http://localhost:8011/docs   # navegador: http://localhost:3011
```

### ¿Cómo se demuestra que la imagen contiene todas las dependencias (prueba sin .venv ni node_modules)?

Procedimiento reversible:

```bash
mv /media/darkseid/DATA/Repos/cuep/backend/.venv /tmp/venv-cuep-prueba10
mv /media/darkseid/DATA/Repos/cuep/frontend/node_modules /tmp/node_modules-cuep-prueba10
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose up --build
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs   # 200
# abrir http://localhost:2014
mv /tmp/venv-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/backend/.venv
mv /tmp/node_modules-cuep-prueba10 /media/darkseid/DATA/Repos/cuep/frontend/node_modules
```

Interpretación: `pip` puso las librerías en `/usr/local/lib/python3.12/site-packages` de la imagen; `npm ci` puso los paquetes en `/app/node_modules` y `next build` generó `/app/.next`. Si levanta sin dependencias en el host, queda demostrado que Docker empaqueta las dependencias. ** Esta prueba NO se ejecutó en este entorno** por el daemon sin permisos: está documentada como prueba recomendada y reproducible.

### ¿Qué hacen `alembic upgrade head` y `python seeds/load.py` en el arranque del backend?

El `CMD` encadena migraciones, semillas y servidor, pero con `;` y marcas `[boot]`: `alembic upgrade head; python seeds/load.py; exec uvicorn app.main:app --host 0.0.0.0 --port 2013`. Así el log dice en qué paso va y un fallo en migraciones o semillas no tumba la API.

- `alembic upgrade head` aplica todas las migraciones hasta la revisión más reciente (necesita `alembic.ini`, con `script_location = alembic`, y el historial copiados en la imagen).
- `python seeds/load.py` siembra la base de forma idempotente: admin, materias, planes, sedes y configuración, con sus plantillas JSON.
- Luego Uvicorn sirve en `0.0.0.0:2013` (imprescindible para escuchar fuera del contenedor).

Si falla migración o semilla, el `&&` detiene el contenedor: no queda una API apuntando a una base sin migrar. El orden se ve en `docker compose logs -f backend`.

### ¿Cómo se construye NEXT_PUBLIC_API_URL y por qué se usa build-arg?

Next.js incrusta las variables `NEXT_PUBLIC_*` **en tiempo de compilación**: cambiarlas en runtime no altera el bundle. Por eso:

```dockerfile
ARG API_URL=http://localhost:2013/api/v1
ENV NEXT_PUBLIC_API_URL=$API_URL
```

y Compose envía `build.args.API_URL: http://localhost:${BACK_PORT:-2013}/api/v1`. Con `BACK_PORT=8011`, el bundle queda apuntando a `http://localhost:8011/api/v1`. Cambiar el puerto exige **reconstruir** la imagen, no solo reiniciar.

### ¿Qué pasó al ejecutar en este entorno y qué se validó en su lugar?

Docker CLI 29.1.3 y Compose v5.8.0 están instalados, pero el daemon no es accesible: `docker info` → `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock`. Por eso **no se construyeron imágenes ni se levantaron contenedores**; toda salida de `up` se documenta como *esperada*, no observada. En su lugar se validó la configuración, que no requiere daemon:

```bash
docker compose config --quiet            # $? = 0
docker compose config --services         # db / backend / frontend
docker compose config                    # código 0, 118 líneas de configuración resuelta
```

Eso confirma: las rutas absolutas de los Dockerfiles se aceptan, los defaults de puertos se interpolan, `environment` prevalece sobre el `DATABASE_URL` de `.env.example` (`db:5432`, no `localhost`) y el healthcheck queda ligado al `depends_on` del backend.

### ¿Cuáles son los comandos exactos de despliegue, en orden, y de verificación?

Desde `programs/program-10`:

1. `cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10`
2. `docker compose config --quiet` → código 0, sin mensajes.
3. `docker compose up --build` → en el build aparecen `pip install --no-cache-dir -r requirements.txt` y `npm ci` + `npm run build`: ahí se empaquetan las dependencias. Al terminar: red, volumen `cuep_db_data`, `db` como `Healthy`, `backend` y `frontend` iniciados.
4. `curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/docs` → `200` (Swagger UI de FastAPI).
5. Navegador: `http://localhost:2014` → portada del CUEP; las llamadas al API van a `http://localhost:2013/api/v1`.
6. `docker compose logs -f backend` → revisiones de Alembic, semillas y `Uvicorn running on http://0.0.0.0:2013`, en ese orden.
7. `docker compose ps` → los tres servicios activos.
8. `docker compose down` → baja todo; el volumen se conserva. `docker compose down --volumes` sí borra la BD.
9. Solo si hay conflicto de puertos: repetir el paso 3 con `FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434` y ajustar URLs a `8011`/`3011`.

### ¿Cómo interpretar `docker compose ps`, `logs -f backend` y `down`?

- `docker compose ps`: estado de cada contenedor. `db` debe aparecer `Up (healthy)`; `backend` y `frontend`, `Up`. Si `db` está `starting`/`unhealthy`, el backend aún no arranca por `service_healthy`. Muestra también los mapeos de puertos publicados, útiles para confirmar sobrescrituras.
- `docker compose logs -f backend`: sigue en tiempo real los logs. `PYTHONUNBUFFERED=1` y `PYTHONDONTWRITEBYTECODE=1` hacen que Alembic, semillas y Uvicorn lleguen sin buffering y sin `.pyc`. El orden de aparición valida el `&&` del `CMD`.
- `docker compose down`: detiene y elimina contenedores y red, **pero conserva `cuep_db_data`**. `down --volumes` elimina también los datos de PostgreSQL.

### Fallo típico: conflicto de puertos

`up` falla con "port is already allocated" si 3000/5432 (o 2014) están ocupados. Solución sin tocar archivos: sobrescribir variables, p. ej. `FRONT_PORT=3011 BACK_PORT=8011 DB_PORT=5434 docker compose up --build`, y usar `curl http://localhost:8011/docs` y `http://localhost:3011`. La lógica de empaquetado no cambia.

### Fallo típico: build sin red

`pip install` y `npm ci` necesitan descargar paquetes durante el build. Sin acceso a red fallan esas capas (no las de `COPY`). Es el mismo motivo por el que no se puede ejecutar nada aquí: el bloqueo es el daemon, no la definición. Comprobar conectividad y reintentar `up --build`; la caché de capas reutilizará lo ya instalado si los manifiestos no cambiaron.

### Fallo típico: secretos en la imagen

Un `COPY . .` metería el `.env` real del backend y el `.env.e2e` del frontend en una capa de la imagen. Aquí se evita con `COPY` explícito de rutas (`alembic.ini alembic app seeds scripts`, y `src public` + configs) y con secretos solo por entorno. En Compose, `env_file` apunta a `.env.example` y `JWT_SECRET`/`WORKER_API_KEY`/contraseña son valores demo marcados como `cambiar-en-produccion`. `EMAIL_DEV_MODE=true` evita necesitar SMTP real. En producción, secretos reales por entorno/secret manager y `.dockerignore` en cada repo.

### Fallo típico: olvidar el healthcheck

Sin `healthcheck`, `depends_on` solo espera a que el contenedor exista, no a que PostgreSQL acepte conexiones. El backend ejecutaría `alembic upgrade head` demasiado pronto y moriría. La pareja `pg_isready` + `condition: service_healthy` garantiza que el arranque de la API empiece con la BD lista.

### ¿Por qué `environment` gana sobre `env_file` y por qué el Dockerfile no tiene secretos?

`env_file` carga la plantilla completa (`.env.example`); `environment` tiene prioridad y se usa para tres cosas: apuntar `DATABASE_URL` a `db:5432` en vez de `localhost`, ajustar `PUBLIC_APP_URL`/`CORS_ORIGINS` al `FRONT_PORT`, y fijar secretos demo + `EMAIL_DEV_MODE=true`. `docker compose config` confirma esa precedencia. Los Dockerfiles solo contienen `ENV` de comportamiento (`PYTHONDONTWRITEBYTECODE`, `PYTHONUNBUFFERED`) y la URL pública de build; ninguna credencial real.

### ¿Cómo traigo a Docker la base real del servidor de desarrollo?

Con `./scripts/importar-dev.sh` (sin argumentos ejecuta `dump → env → restore → up`). El script se conecta por SSH a `root@castelancarpinteyro.com`, ejecuta `sudo -u postgres pg_dump -Fp --clean --if-exists -d cuep` en `/opt/cuep`, baja el `.env` del backend, restaura el SQL en el contenedor `db` con `psql` y levanta el stack con un override. No hay que editar el `docker-compose.yml` versionado.

### ¿Por qué el dump es SQL plano y no binario (`-Fc`)?

Porque el servidor de desarrollo tiene PostgreSQL 17 y la imagen del compose usa PostgreSQL 16. Un volcado `-Fc` de 17 lleva una versión de cabecera que `pg_restore` de 16 no entiende ("unsupported version"). El SQL plano es portable entre versiones y se aplica con `psql`, que sí viene en la imagen `postgres:16`.

### ¿Qué secretos copia el script y dónde quedan?

Copia el `.env` real completo: `DATABASE_URL`, `JWT_SECRET`, `TOTP_ENCRYPTION_KEY`, `R2_*`, `SMTP_*`, `TEXTBEE_*`, `SMS_*`. Reescribe la `DATABASE_URL` para que apunte al servicio `db:5432` **con la contraseña local** (`DB_PASSWORD`), porque el rol `cuep` del contenedor no tiene la contraseña del servidor; tras restaurar, el script ejecuta `ALTER ROLE cuep WITH PASSWORD ...` para que rol y Compose coincidan. Todo queda en `.env.dev-import` con permisos `600`, en `backups/cuep-dev.sql` y en `docker-compose.dev-data.override.yml`; los tres están en el `.gitignore` del programa, así que nunca se commitean.

### ¿Por qué la API no arrancaba aunque el frontend sí?

Porque el `.env` importado traía la contraseña de base de datos del **servidor**, mientras que el volumen local de PostgreSQL tiene la del compose. El backend fallaba al conectar y moría antes de levantar Uvicorn, así que el puerto `2013` no escuchaba (el front respondía igual porque no depende de la API para renderizar). Se diagnostica con `psql -h 127.0.0.1 -p 5434 -U cuep -d cuep` (falla con `password authentication failed`) y se arregla alineando la contraseña del rol con `DB_PASSWORD`. Como defensa extra, el `CMD` del backend ejecuta las semillas con `||` en lugar de `&&`: si chocan con la base importada, la API sigue levantando.

### ¿El daemon me pide sudo? ¿Y si el puerto está ocupado?

Dos incidencias reales al ejecutar el stack: `docker compose up --build` sin privilegios responde `permission denied while trying to connect to the docker API at unix:///var/run/docker.sock` (la solución es `sudo docker compose up --build`, y el script `importar-dev.sh` detecta ese caso y usa `sudo -E env` automáticamente), y el `frontend` puede morir con `Bind for 0.0.0.0:3001 failed: port is already allocated` si el host ya tiene ese puerto ocupado. Por eso los puertos por defecto son 2013 (backend), 2014 (frontend) y 5434 (base de datos), comprobados libres. Si aun así se ocuparan, se liberan (`sudo ss -ltnp | grep 2014`) o se levantan con `sudo env FRONT_PORT=3011 BACK_PORT=2013 DB_PORT=5434 docker compose up --build -d`. Ninguno de los dos casos invalida el empaquetado: las imágenes se construyen igual.

### ¿Qué mensajes del build son errores y cuáles son avisos?

Durante el build del frontend aparecen advertencias `EBADENGINE` (paquetes de desarrollo como `@slidev/cli`, `mermaid` o `pdfjs-dist` piden Node 22 y la imagen usa Node 20) y reintentos de descarga de fuentes de Google Fonts. No son fallos: el build acaba con `✓ Compiled successfully` y genera las 58 páginas estáticas. En el backend, `pip install` instala las 40 dependencias fijadas y el `RUN pip install` es la capa que demuestra el empaquetado.

### ¿Por qué el front dice "No pudimos cargar las sedes"?

Porque esa llamada la hace el **navegador**: `src/app/sedes/page.tsx` es un componente cliente (`"use client"`) que usa React Query, y `api.get("/sedes")` sale del navegador hacia `NEXT_PUBLIC_API_URL` = `http://localhost:2013/api/v1`. Si el contenedor `backend` no está corriendo, el puerto 2013 del host no responde y React Query marca la consulta como error, que es exactamente ese mensaje. El front puede verse perfecto mientras la API está caída: son procesos independientes.

### ¿Cómo lo compruebo y cómo lo resuelvo?

`curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/api/v1/sedes` devuelve `000` si la API está caída y `200` si responde. Como la app, la base importada y Alembic están verificados, existe `scripts/backend-host.sh`: ejecuta la API de CUEP en el host (venv del proyecto + `.env` importado + base real en `127.0.0.1:5434`) en el puerto 2013, y el navegador del front en 2014 ya carga las sedes. Para volver al modo Docker hay que detener ese proceso primero, porque ocupa el puerto 2013.

### ¿Cómo enciendo y apago los contenedores en la clase?

Con `scripts/stack.sh`, un comando por acción: `up` (construye, levanta y espera a que backend y frontend estén `healthy`), `stop` (apaga conservando datos), `start` (enciende sin reconstruir, es instantáneo), `restart`, `down` (elimina contenedores y red pero conserva la base), `status` (tabla + comprobación de la API) y `reset` (borra también el volumen). `check` hace el preflight de daemon y puertos antes de empezar.

### ¿Qué garantiza el "blindaje" del compose?

Cuatro cosas: (1) un `healthcheck` real por servicio, así Compose sabe si la API **responde** y no solo si el proceso existe; (2) `frontend.depends_on: backend: condition: service_healthy`, de modo que la web solo levanta cuando la API ya está sana; (3) `init: true`, que pone `tini` como PID 1 para que Uvicorn y Next reciban `SIGTERM` y cierren limpio, más `stop_grace_period` para el margen de cierre; (4) `restart: unless-stopped`, para que un contenedor caído se levante solo. Y `stack.sh up` verifica la API con `curl` al final: si no responde, muestra los logs del backend en la misma consola.

### ¿Por qué `ModuleNotFoundError: No module named 'app'` dentro del contenedor?

Porque los **scripts de consola no añaden el directorio de trabajo al `sys.path`**. `uvicorn` y `alembic` son entry points que `pip` instala en `/usr/local/bin`, así que `sys.path[0]` es ese directorio, no `/app` (donde se copió el código). En el host sí funcionaba porque se ejecutaba desde la raíz del proyecto. Se comprueba así: `cd /tmp && /ruta/al/backend/.venv/bin/uvicorn app.main:app` falla, y desde la raíz del backend funciona. La solución es `ENV PYTHONPATH=/app` en la imagen (más `--app-dir /app` en la invocación de Uvicorn).

### Consecuencia de activar las credenciales reales

SMTP y TextBee quedan operativos: los correos y SMS que dispare la aplicación desde el contenedor son reales y llegan a destinatarios reales. El script lo advierte pero no pide confirmación. La restauración además usa `--clean`, por lo que la base local se convierte en una réplica de la de desarrollo y pierde los datos demo anteriores. Para volver al modo demo: `docker compose down` y levantar sin el override.
