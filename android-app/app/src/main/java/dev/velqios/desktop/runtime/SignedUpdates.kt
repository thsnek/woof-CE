package dev.velqios.desktop.runtime

import android.content.Context
import dev.velqios.desktop.data.VelqiReleaseManifest
import java.security.*
import java.security.spec.X509EncodedKeySpec
import java.util.Base64
import org.json.JSONObject

internal fun newerVersion(candidate:String, current:String):Boolean {
    if (current.isBlank()) return true
    if (!current.matches(Regex("[0-9]{1,8}([.][0-9]{1,8}){2}"))) return false
    val a = candidate.split('.').map { it.toInt() }
    val b = current.split('.').map { it.toInt() }
    return (0..2).firstOrNull { a[it]!=b[it] }?.let { a[it]>b[it] } ?: false
}

internal fun Context.readRelease(raw:String, channel:String, incremental:Boolean):VelqiReleaseManifest {
    val env = JSONObject(raw)
    val bytes = Base64.getDecoder().decode(env.getString("payload"))
    val pem = assets.open("ota.pem").bufferedReader().useLines { lines ->
        lines.filterNot { it.startsWith("---") }.joinToString("")
    }
    val key = KeyFactory.getInstance("RSA").generatePublic(X509EncodedKeySpec(Base64.getDecoder().decode(pem)))
    require(Signature.getInstance("SHA256withRSA").run {
        initVerify(key)
        update(bytes)
        verify(Base64.getDecoder().decode(env.getString("signature")))
    }) { "Invalid release signature" }
    val data = JSONObject(String(bytes, Charsets.UTF_8))
    require(data.getInt("schema")==1 && data.getString("channel")==channel &&
        data.getLong("expires")>System.currentTimeMillis()/1000) { "Expired or incompatible channel" }
    val target = "standalone-arm64"
    val m = data.getJSONObject("targets").getJSONObject(target)
    require(m.getString("target")==target && m.getString("package_name")==packageName &&
        m.getInt("min_sdk")<=android.os.Build.VERSION.SDK_INT && m.getString("arch")=="arm64-v8a" &&
        "arm64-v8a" in android.os.Build.SUPPORTED_ABIS)
    if (incremental) m.put("runtime",m.getJSONObject("patch"))
    for (name in listOf("runtime","apk")) {
        val a = m.getJSONObject(name)
        require(a.getString("filename").matches(Regex("[a-zA-Z0-9][a-zA-Z0-9._-]+")) &&
            a.getString("sha256").matches(Regex("[a-f0-9]{64}")) && a.getLong("size_bytes")>0 &&
            a.getString("version").matches(Regex("[0-9]+([.][0-9]+){2}")) &&
            a.getString("url").startsWith("https://github.com/thsnek/velqios/releases/download/"))
    }
    return VelqiReleaseManifest.parse(m.toString())
}
