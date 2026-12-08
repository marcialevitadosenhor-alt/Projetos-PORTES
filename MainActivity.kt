package com.autoport.app

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.FolderOpen
import androidx.compose.material.icons.filled.Gamepad
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.documentfile.provider.DocumentFile
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.Locale

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent { AutoPortScreen() }
    }
}

data class ScanReport(
    val title: String,
    val totalFiles: Int,
    val totalBytes: Long,
    val engines: List<String>,
    val indicators: List<String>,
    val warnings: List<String>
)

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun AutoPortScreen() {
    val context = androidx.compose.ui.platform.LocalContext.current
    val scope = rememberCoroutineScope()
    var report by remember { mutableStateOf<ScanReport?>(null) }
    var busy by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf("Selecione a pasta do jogo para começar.") }

    val folderPicker = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocumentTree()
    ) { uri: Uri? ->
        if (uri != null) {
            context.contentResolver.takePersistableUriPermission(
                uri, Intent.FLAG_GRANT_READ_URI_PERMISSION
            )
            busy = true
            status = "Analisando arquivos..."
            scope.launch {
                report = withContext(Dispatchers.IO) { scanFolder(context, uri) }
                busy = false
                status = "Análise concluída. Isto é um diagnóstico inicial, não uma conversão."
            }
        }
    }

    val zipPicker = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            busy = true
            status = "Arquivo selecionado. A leitura profunda de arquivos compactados será adicionada na próxima versão."
            report = ScanReport(
                title = queryName(context, uri),
                totalFiles = 1,
                totalBytes = runCatching {
                    context.contentResolver.openAssetFileDescriptor(uri, "r")?.use { it.length } ?: 0L
                }.getOrDefault(0L),
                engines = emptyList(),
                indicators = listOf("Arquivo compactado selecionado"),
                warnings = listOf("Nesta versão, selecione a pasta já extraída para identificar a engine.")
            )
            busy = false
        }
    }

    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = androidx.compose.ui.graphics.Color(0xFF8B80FF),
            background = androidx.compose.ui.graphics.Color(0xFF10111A),
            surface = androidx.compose.ui.graphics.Color(0xFF1A1C29)
        )
    ) {
        Scaffold(containerColor = MaterialTheme.colorScheme.background) { padding ->
            LazyColumn(
                modifier = Modifier.fillMaxSize().padding(padding).padding(20.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp)
            ) {
                item {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(Icons.Default.Gamepad, null, tint = MaterialTheme.colorScheme.primary,
                            modifier = Modifier.size(34.dp))
                        Spacer(Modifier.width(10.dp))
                        Column {
                            Text("AutoPort", style = MaterialTheme.typography.headlineMedium)
                            Text("Analisador de jogos • versão 0.1.0",
                                color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                    }
                }
                item {
                    Card {
                        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                            Text("Análise automática", style = MaterialTheme.typography.titleLarge)
                            Text("Escolha a pasta extraída de um jogo de PC. O AutoPort procura sinais de engines e componentes conhecidos.")
                            Button(
                                onClick = { folderPicker.launch(null) },
                                enabled = !busy,
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Icon(Icons.Default.FolderOpen, null)
                                Spacer(Modifier.width(8.dp))
                                Text("Selecionar pasta do jogo")
                            }
                            OutlinedButton(
                                onClick = { zipPicker.launch(arrayOf("application/zip", "application/x-7z-compressed", "application/octet-stream")) },
                                enabled = !busy,
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Icon(Icons.Default.Search, null)
                                Spacer(Modifier.width(8.dp))
                                Text("Selecionar arquivo compactado")
                            }
                            if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                            Text(status, color = MaterialTheme.colorScheme.onSurfaceVariant)
                        }
                    }
                }
                report?.let { r ->
                    item { Text("Relatório", style = MaterialTheme.typography.titleLarge) }
                    item {
                        Card {
                            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                Text(r.title, style = MaterialTheme.typography.titleMedium)
                                Text("Arquivos examinados: ${r.totalFiles}")
                                Text("Tamanho contabilizado: ${formatBytes(r.totalBytes)}")
                                Text("Engines prováveis: ${if (r.engines.isEmpty()) "Não identificada" else r.engines.joinToString()}")
                            }
                        }
                    }
                    item { Text("Indicadores encontrados", style = MaterialTheme.typography.titleMedium) }
                    items(r.indicators) { Text("• $it") }
                    if (r.warnings.isNotEmpty()) {
                        item { Text("Observações", style = MaterialTheme.typography.titleMedium) }
                        items(r.warnings) { Text("• $it", color = MaterialTheme.colorScheme.tertiary) }
                    }
                    item {
                        Text(
                            "Próxima etapa: análise de dependências, mapeamento de controles e criação de um plano de port. Nenhum arquivo do jogo é alterado nesta versão.",
                            color = MaterialTheme.colorScheme.onSurfaceVariant
                        )
                    }
                }
                item {
                    Text("Destinos planejados: PlayStation 3 • Xbox 360",
                        color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
        }
    }
}

private fun scanFolder(context: android.content.Context, uri: Uri): ScanReport {
    val root = DocumentFile.fromTreeUri(context, uri)
    val queue = ArrayDeque<DocumentFile>()
    if (root != null) queue.add(root)
    var count = 0
    var bytes = 0L
    val names = mutableListOf<String>()
    val indicators = linkedSetOf<String>()
    val warnings = linkedSetOf<String>()
    val maxFiles = 15000

    while (queue.isNotEmpty() && count < maxFiles) {
        val item = queue.removeFirst()
        if (item.isDirectory) {
            item.listFiles().forEach { queue.add(it) }
        } else {
            count++
            bytes += item.length().coerceAtLeast(0L)
            val name = item.name ?: continue
            names.add(name.lowercase(Locale.ROOT))
            val lower = name.lowercase(Locale.ROOT)
            when {
                lower.endsWith(".mfa") -> indicators.add("Projeto-fonte Clickteam (.mfa)")
                lower.endsWith(".exe") -> indicators.add("Executável Windows (.exe)")
                lower.endsWith(".dll") -> indicators.add("Biblioteca Windows (.dll)")
                lower.endsWith(".pak") || lower.endsWith(".utoc") || lower.endsWith(".ucas") ->
                    indicators.add("Possíveis arquivos de pacote Unreal Engine")
                lower.endsWith(".assets") || lower.endsWith(".bundle") ->
                    indicators.add("Possíveis assets Unity")
                lower.endsWith(".pck") || lower == "project.godot" ->
                    indicators.add("Possíveis arquivos Godot")
                lower.endsWith(".so") -> indicators.add("Biblioteca nativa Linux/Android (.so)")
                lower.endsWith(".xex") -> indicators.add("Executável Xbox (.xex)")
            }
        }
    }

    if (count >= maxFiles) warnings.add("Limite de $maxFiles arquivos atingido; a análise pode estar incompleta.")
    if (bytes == 0L) warnings.add("Não foi possível obter o tamanho de alguns arquivos pelo provedor de documentos.")

    val engines = mutableListOf<String>()
    if (names.any { it.endsWith(".mfa") || it.contains("cnc") || it.contains("fusion") })
        engines.add("Clickteam (indício; confirmar projeto e versão)")
    if (names.any { it.endsWith(".pak") || it.endsWith(".utoc") || it.endsWith(".ucas") })
        engines.add("Unreal Engine (provável)")
    if (names.any { it.endsWith(".assets") || it.endsWith(".bundle") || it.contains("unityplayer") })
        engines.add("Unity (provável)")
    if (names.any { it == "project.godot" || it.endsWith(".pck") })
        engines.add("Godot (provável)")
    if (engines.isEmpty()) warnings.add("Engine não identificada pelos nomes dos arquivos. Isso não significa que o jogo seja incompatível.")
    if (names.any { it.endsWith(".exe") } && names.any { it.endsWith(".dll") })
        indicators.add("Estrutura comum de aplicativo Windows")

    return ScanReport(
        title = root?.name ?: "Pasta selecionada",
        totalFiles = count,
        totalBytes = bytes,
        engines = engines,
        indicators = indicators.toList().ifEmpty { listOf("Nenhum indicador conhecido encontrado") },
        warnings = warnings.toList()
    )
}

private fun queryName(context: android.content.Context, uri: Uri): String {
    return runCatching {
        context.contentResolver.query(uri, null, null, null, null)?.use { c ->
            val index = c.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME)
            if (c.moveToFirst() && index >= 0) c.getString(index) else "Arquivo selecionado"
        } ?: "Arquivo selecionado"
    }.getOrDefault("Arquivo selecionado")
}

private fun formatBytes(bytes: Long): String {
    if (bytes < 1024) return "$bytes B"
    val kb = bytes / 1024.0
    if (kb < 1024) return "%.1f KB".format(kb)
    val mb = kb / 1024.0
    if (mb < 1024) return "%.1f MB".format(mb)
    return "%.2f GB".format(mb / 1024.0)
}
