# Guide d'Exécution - HYB CSP Solver

## 1. Compilation du Projet

Une fois les Command Line Tools installés, exécutez ces commandes :

```bash
# Se placer dans le répertoire du projet
cd /Users/madanibezoui/Documents/Projects/csp_fev_26

# Créer et compiler le projet
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.ncpu)
```

Cela créera l'exécutable `hyb_solver` dans le dossier `build/`.

## 2. Exécution du Solver

### Commande de Base

```bash
# Depuis le dossier racine du projet
./build/hyb_solver
```

### Votre Commande Originale

```bash
./build/hyb_solver --timeout 300 --algorithms str2,str3,compact_table,adabit,hyperpat,hyb
```

### Options Disponibles

| Option | Valeur par Défaut | Description |
|--------|-------------------|-------------|
| `--benchmarks <dir>` | `benchmarks/` | Dossier contenant les fichiers XCSP XML |
| `--results <dir>` | `results/` | Dossier de sortie pour les résultats CSV |
| `--timeout <sec>` | `100` | Timeout par instance (secondes) |
| `--parsing-timeout <s>` | `10` | Timeout de parsing par instance |
| `--algorithms <list>` | tous (6 algos) | Liste d'algorithmes séparés par des virgules |
| `--verbose` | désactivé | Sortie diagnostique détaillée |

### Algorithmes Disponibles

- `str2` - STR2 (tabular)
- `str3` - STR3 (tabular + residual support)
- `compact_table` - Compact-Table (bitset)
- `adabit` - AdaBit (bitset + cache)
- `hyperpat` - HyperPat (bitset + pattern)
- `hyb` - **HYB** (hybrid vectorized, l'algorithme principal)

## 3. Préparation des Benchmarks

Placez vos fichiers XCSP 2.1 (XML) dans le dossier `Benchmarks/` :

```bash
# Créer le dossier s'il n'existe pas
mkdir -p Benchmarks

# Exemple : copier des fichiers XCSP
cp /chemin/vers/vos/instances/*.xml Benchmarks/
```

## 4. Résultats

Les résultats seront sauvegardés dans `results/results.csv` avec les colonnes suivantes :

- instance, algorithm, success, time, nodes, backtracks
- propagation_time, search_time, support_checks, bitwise_ops
- cache_hits, cache_misses, cache_hit_rate, revisions
- propagations, domain_reductions, constraint_checks
- et plus...

## 5. Exemple Complet

```bash
# 1. Compiler
cd /Users/madanibezoui/Documents/Projects/csp_fev_26
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(sysctl -n hw.ncpu)

# 2. Créer le dossier de benchmarks (si nécessaire)
cd ..
mkdir -p Benchmarks

# 3. Exécuter avec tous les algorithmes, timeout de 300s
./build/hyb_solver --timeout 300 --algorithms str2,str3,compact_table,adabit,hyperpat,hyb --verbose

# 4. Consulter les résultats
cat results/results.csv
```

## 6. Vérification de l'Installation

Pour vérifier que les Command Line Tools sont installés :

```bash
xcode-select -p
# Devrait afficher : /Library/Developer/CommandLineTools
# Ou : /Applications/Xcode.app/Contents/Developer

# Vérifier le compilateur
clang++ --version
# Devrait afficher AppleClang version 15 ou supérieure
```

## Notes

- Les modifications apportées à `CMakeLists.txt` permettent la compilation sur Apple Silicon
- TinyXML2 a été installé via Homebrew pour éviter les erreurs de compilation
- Le flag `-march=native` a été retiré pour la compatibilité
