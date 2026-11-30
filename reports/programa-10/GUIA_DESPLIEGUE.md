# Guía de despliegue — CUEP en Docker (programa 10)

Guía operativa para levantar, verificar, detener y volver a encender el stack
**solo con comandos de Docker Compose**, sin depender de los scripts del
programa. Pensada para la presentación en clase: cada bloque se puede copiar y
pegar tal cual.

> **Los datos de desarrollo NO se importan con esta guía.** La carga de la base
> real se hace **fuera de Docker y antes** (sobre el host, contra la base ya
> importada), para garantizar datos de prueba antes de la demo. Ver la sección
> 17 del reporte.

---

## 0. Requisitos y comprobación previa

| Requisito | Cómo comprobarlo |
|---|---|
| Docker Engine | `docker --version` |
| Docker Compose v2 | `docker compose version` |
| Permisos del daemon | `docker info` (si da `permission denied`, usa `sudo docker …`) |
| Puertos 2013 (API), 2014 (web) y 5434 (base) libres | `ss -ltn \| grep -E ':(2013\|2014\|5434)'` |

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10
docker compose config --quiet && echo "compose valido"
```

`docker compose config` no necesita el daemon: valida el archivo y muestra el
resultado final (servicios, puertos, variables y healthchecks).

---

## 1. Variables de entorno

Los puertos y la contraseña de la base son variables de Compose con valores por
defecto. Si en tu equipo hay conflictos, expórtalas **antes** de cada comando:

```bash
export BACK_PORT=2013      # API (FastAPI/Uvicorn)
export FRONT_PORT=2014     # Web (Next.js)
export DB_PORT=5434        # PostgreSQL publicado en el host
export DB_PASSWORD=cuep_demo_password
```

Si usas `sudo`, el entorno no se hereda: usa `sudo -E env …` o repite los
`export` dentro del `sudo`.

---

## 2. Construir las imágenes

```bash
docker compose build
```

Qué hace, servicio por servicio:

- **backend**: `FROM python:3.12-slim` → `pip install --no-cache-dir -r requirements.txt`
  (FastAPI, Uvicorn, SQLAlchemy 2 async, Alembic, asyncpg, Pydantic v2, JWT,
  ReportLab, boto3…) → copia el código → `alembic upgrade head` + semillas.
- **frontend**: `FROM node:20-alpine` → `npm ci` (Next.js 14, React 18, Tailwind,
  shadcn…) → `npm run build` → `next start`.
- **db**: imagen oficial `postgres:16`.

Los Dockerfiles viven en este repo (`programs/program-10/`) y los contextos de
build son los repos hermanos `cuep/backend` y `cuep/frontend`.

---

## 3. Levantar el stack

```bash
docker compose up -d
```

Con `sudo`:

```bash
sudo -E docker compose up -d
```

Qué ocurre y en qué orden (por eso es determinista):

1. `db` arranca y su `healthcheck` (`pg_isready`) debe pasar.
2. `backend` arranca (espera a `db` sano), ejecuta migraciones y semillas y
   sirve Uvicorn en el puerto 2013.
3. `frontend` arranca **solo cuando `backend` está `healthy`**, y sirve Next.js
   en el puerto 2014.

`init: true` pone `tini` como PID 1 en ambos para que respondan bien al
`SIGTERM`, y `restart: unless-stopped` hace que un contenedor caído se levante
solo.

---

## 4. Verificar que todo está en pie

```bash
docker compose ps
```

Debe mostrar `db`, `backend` y `frontend` con estado `healthy` o `running`.

Comprobaciones desde el host:

```bash
# La API responde (200)
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/openapi.json

# La API devuelve las sedes (200 con datos)
curl -s http://localhost:2013/api/v1/sedes | head -c 200

# La web responde (200)
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2014/
```

Y en el navegador: `http://localhost:2014`.

---

## 5. Ver los logs

```bash
docker compose logs -f backend     # migraciones, semillas, Uvicorn
docker compose logs -f frontend    # servidor de Next
docker compose logs -f db          # PostgreSQL
docker compose logs --tail 50 backend   # últimas 50 líneas, sin seguir
```

---

## 6. Detener, encender y apagar

| Acción | Comando | Qué conserva |
|---|---|---|
| **Detener** (pausa para la clase) | `docker compose stop` | contenedores, imágenes y base |
| **Encender** (rapidísimo) | `docker compose start` | todo |
| **Reiniciar** | `docker compose restart` | todo |
| **Apagar y limpiar** | `docker compose down` | conserva el volumen `cuep_db_data` |
| **Apagar y borrar la base** | `docker compose down --volumes` | borra también los datos |

> `stop`/`start` **reutilizan los contenedores existentes**: no aplican
> cambios del `docker-compose.yml`. Si acabas de cambiar el compose (por ejemplo,
> un `healthcheck` nuevo), usa `docker compose up -d --force-recreate` para que
> los contenedores se vuelvan a crear con la configuración actual.

Para volver a levantar tras un `down`, el build se reutiliza desde la caché:

```bash
docker compose up -d
```

---

## 7. Reconstruir solo un servicio

```bash
docker compose up -d --build backend     # rehace la imagen del backend
docker compose up -d --build frontend    # rehace la imagen del front
```

Rehacer solo el front con otra URL de API (por ejemplo si cambiaste el puerto
del backend):

```bash
docker compose build --build-arg API_URL=http://localhost:2013/api/v1 frontend
docker compose up -d frontend
```

---

## 8. Reinicio total

```bash
docker compose down --volumes
docker compose build
docker compose up -d
```

---

## 9. Problemas frecuentes

### `Bind for 0.0.0.0:2013/tcp: address already in use`

El puerto ya está ocupado en el host. Suele ser la API ejecutada **fuera de
Docker** (por ejemplo `scripts/backend-host.sh`) o un contenedor anterior:

```bash
sudo ss -ltnp | grep 2013
```

Detén ese proceso y vuelve a levantar:

```bash
sudo docker compose up -d
```

### `container ... has no healthcheck configured`

El contenedor se creó con una versión anterior del `docker-compose.yml` (sin el
`healthcheck` del backend) y `start` no lo recrea. Obliga a recrear:

```bash
sudo docker compose up -d --force-recreate --build
```

### `ModuleNotFoundError: No module named 'app'`

Los scripts de consola (`uvicorn`, `alembic`) **no** añaden el directorio de
trabajo al `sys.path`, así que el paquete `app` no se encuentra dentro del
contenedor. Se resuelve con `ENV PYTHONPATH=/app` en el `backend.Dockerfile`
(ya aplicado) y con `--app-dir /app` al invocar Uvicorn. Si lo ves, es que la
imagen se construyó con un Dockerfile anterior:

```bash
sudo docker compose up -d --build --force-recreate backend
```

### `permission denied while trying to connect to the docker API`

El daemon requiere privilegios:

```bash
sudo docker compose up -d
```

### `Bind for 0.0.0.0:2014 failed: port is already allocated`

Hay un proceso en ese puerto del host:

```bash
sudo ss -ltnp | grep 2014
```

Libéralo o usa otro puerto:

```bash
sudo -E env FRONT_PORT=3011 docker compose up -d
```

### El contenedor `backend` queda `unhealthy` o reinicia en bucle

Mira su log: ahí está la causa (migración, variables o conexión a la base):

```bash
docker compose logs --tail 40 backend
```

Cosas que suele estar mal:

- **La contraseña de la base no coincide** con la del volumen. Debe ser la misma
  en `POSTGRES_PASSWORD` y en `DATABASE_URL`; por eso ambas usan
  `${DB_PASSWORD:-cuep_demo_password}`.
- **Faltan migraciones**: si la base está en una revisión que el código no
  conoce, `alembic upgrade head` falla. Comprueba con
  `docker compose exec backend alembic current`.

### La web muestra “No pudimos cargar las sedes”

La página de sedes es un componente de cliente: la petición sale del navegador a
`http://localhost:2013/api/v1/sedes`. Si devuelve error, la API no está
sirviendo:

```bash
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/api/v1/sedes
```

Si es `000`, la API está caída: revisa `docker compose ps` y los logs del
backend. Si es `500`, la API vive pero falla la consulta: mira el log del
backend para ver el error de base de datos.

### El navegador se queja de CORS

`CORS_ORIGINS` del compose debe incluir el origen exacto del front
(`http://localhost:${FRONT_PORT}`). Si cambiaste el puerto del front, levántalo
con la variable de entorno coherente para que se regenere el valor.

---

## 10. Cheat sheet

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-10

docker compose config --quiet      # validar
docker compose build                # construir
docker compose up -d                # levantar
docker compose ps                   # estado
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2013/openapi.json
curl -s -o /dev/null -w '%{http_code}\n' http://localhost:2014/
docker compose logs -f backend      # logs
docker compose stop                 # detener
docker compose start                # encender
docker compose restart              # reiniciar
docker compose down                 # apagar (conserva la base)
docker compose down --volumes       # apagar y borrar la base
```

---

## 11. Nota sobre los datos

Esta guía **no** incluye la importación de la base de desarrollo. Esa operación
se hace a propósito **fuera de Docker y antes** de la demostración, sobre el
host, para que el stack de la clase arranque siempre con datos de prueba ya
verificados y para no depender de la red del servidor durante la presentación.
La sección 17 del reporte documenta ese procedimiento y sus riesgos (envío de
correos y SMS reales).
