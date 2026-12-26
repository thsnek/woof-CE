package dev.velqios.desktop.runtime

import android.content.Context
import android.net.ConnectivityManager
import android.net.LocalServerSocket
import android.net.LocalSocket
import java.io.DataInputStream
import java.io.File
import java.net.InetAddress
import java.util.UUID
import java.util.concurrent.*

/** Session-scoped resolver. Android applies app VPN, Private DNS and network routing. */
internal class AndroidResolver(context:Context, private val paths:RuntimePaths) {
    private val cm=context.getSystemService(ConnectivityManager::class.java)
    private val name="velqi-"+UUID.randomUUID()
    private val server=LocalServerSocket(name)
    private val workers=ThreadPoolExecutor(0,4,10,TimeUnit.SECONDS,SynchronousQueue<Runnable>())
    @Volatile private var closed=false

    private val callback=object:ConnectivityManager.NetworkCallback() {
        override fun onLinkPropertiesChanged(network:android.net.Network, properties:android.net.LinkProperties) {
            if(network==cm?.activeNetwork) refresh()
        }
        override fun onLost(network:android.net.Network) { refresh() }
    }

    @Synchronized private fun refresh() {
        if(closed) return
        val link=cm?.activeNetwork?.let { cm.getLinkProperties(it) }
        val servers=if(link?.isPrivateDnsActive==true) emptyList() else link?.dnsServers.orEmpty()
        val tmp=File(paths.runDir,"resolv.tmp")
        tmp.writeText(servers.take(3).joinToString("") { "nameserver "+it.hostAddress+"\n" }+"options timeout:2 attempts:2\n")
        android.system.Os.rename(tmp.path,File(paths.runDir,"resolv.conf").path)
    }

    fun start() {
        refresh()
        cm?.registerDefaultNetworkCallback(callback)
        File(paths.runDir,"resolver").writeText(name)
        Thread({
            while (!closed) {
                val client=runCatching { server.accept() }.getOrNull() ?: break
                try { workers.execute { client.use { runCatching { answer(it) } } } }
                catch (_:RejectedExecutionException) { client.close() }
            }
        },"VelqiResolver").apply { isDaemon=true; start() }
    }

    private fun answer(socket:LocalSocket) {
        if(socket.peerCredentials.uid!=android.os.Process.myUid()) return
        socket.soTimeout=5000
        val input=DataInputStream(socket.inputStream)
        val width=when(input.readUnsignedByte()) { 4->4;6->16;else->return }
        val host=ByteArray(input.readUnsignedByte())
        input.readFully(host)
        val network=cm?.activeNetwork ?: return
        val addresses=try {
            network.getAllByName(String(host,Charsets.US_ASCII)).map { it.address }.filter { it.size==width }.take(16)
        } catch (_:java.net.UnknownHostException) { emptyList() }
        val output=socket.outputStream
        output.write(addresses.size)
        addresses.forEach { output.write(it) }
        output.flush()
    }

    fun close() {
        closed=true
        runCatching { cm?.unregisterNetworkCallback(callback) }
        workers.shutdownNow()
        runCatching { server.close() }
        File(paths.runDir,"resolver").delete()
    }
}
