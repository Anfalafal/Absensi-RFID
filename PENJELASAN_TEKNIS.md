# Penjelasan Teknis Proyek Absensi RFID

Halo! File ini dibuat untuk membantu kamu memahami bagaimana proyek **Sistem Absensi RFID Berbasis IoT** ini bekerja secara menyeluruh. Penjelasan ini disusun sesederhana mungkin agar kamu siap mempresentasikannya dengan lancar.

---

## 1. Struktur Folder

Proyek ini terbagi menjadi dua bagian besar: **Hardware (ESP32)** dan **Software (Laravel Backend)**.

### A. Root Directory (Utama)
- `esp32_rfid_absensi.ino`: Ini adalah "otak" dari perangkat keras ESP32. Berisi semua instruksi untuk membaca kartu RFID, menampilkan teks di LCD, dan mengirim data ke internet.
- `absensi-dg/`: Folder ini berisi kode program Laravel yang berjalan di server/komputer untuk menampung dan mengolah semua data absensi.

### B. Folder Penting di Laravel (`absensi-dg/`)
1.  **`app/Http/Controllers/Api/`**: Tempat logika utama API berada. Di sini ada `AttendanceApiController` (mengatur proses masuk/pulang) dan `RfidApiController` (mengatur pendaftaran kartu baru).
2.  **`app/Models/`**: Definisi "Tabel" database. Contohnya: `Student.php` (data siswa), `Attendance.php` (catatan kehadiran), dan `AttendanceSetting.php` (pengaturan jam masuk/pulang).
3.  **`routes/api.php`**: Daftar "alamat" (endpoint) yang dipanggil oleh ESP32 melalui internet.
4.  **`database/migrations/`**: Kerangka untuk membuat tabel-tabel di database (MySQL).

---

## 2. Alur Data Utama

Bagaimana data berpindah dari **Kartu RFID** hingga masuk ke **Layar Monitor**?

1.  **Inisialisasi (Persiapan)**:
    - Saat dinyalakan, ESP32 konek ke WiFi dan mengambil pengaturan jam (NTP).
    - ESP32 memanggil API `/rfid/settings` untuk tahu jam berapa mulai absen masuk dan jam berapa absen pulang.
2.  **Proses Tap Kartu**:
    - Siswa menempelkan kartu ke sensor RFID.
    - ESP32 membaca kode unik (UID) dari kartu tersebut.
3.  **Pengiriman Data**:
    - ESP32 mengirim data UID dan tipe absen (Masuk atau Pulang) ke server Laravel melalui **HTTP POST** dalam format **JSON**.
4.  **Logika Backend (Server)**:
    - Laravel menerima UID, lalu mencari: "Ini kartu milik siapa?".
    - Jika ketemu, Laravel mencatat waktu saat ini ke tabel `attendances`.
    - Server membalas dengan kode status (contoh: `BERHASIL_MASUK` atau `SUDAH_ABSEN`).
5.  **Output (Hasil)**:
    - ESP32 menerima balasan dari server.
    - Jika sukses, LCD menampilkan nama siswa, dan Buzzer berbunyi "Pip-Pip-Pip!".

### C. Flowchart Sistem

Berikut adalah representasi visual (Flowchart) dari cara kerja alat dan sistem saat beroperasi:

```mermaid
graph TD
    A[Mulai / Alat Dinyalakan] --> B[ESP32 Terhubung ke WiFi & Sinkronasi Jam NTP]
    B --> C[Alat Standby]
    
    C --> D{Apakah ada kartu di-tap?}
    D -- Ya --> E[Membaca UID Kartu]
    D -- Tidak --> C
    
    E --> F{Mode Sistem?}
    
    %% Alur Registrasi
    F -- Mode Registrasi --> G[Kirim UID ke API Pendaftaran]
    G --> H{Cek Database}
    H -- Berhasil --> I[Tampilkan "Kartu Terdaftar", Buzzer OK]
    H -- Gagal --> J[Tampilkan Error, Buzzer Gagal]
    
    %% Alur Absensi
    F -- Mode Absensi --> K[Cek Jam Saat Ini]
    K --> L{Dalam Rentang Jam Absen?}
    L -- Tidak --> M[Ditolak: "Luar Jam Absen"]
    L -- Ya (Masuk/Pulang) --> N[Kirim UID ke API Absensi]
    
    N --> O{Respon Database Laravel}
    O -- Sukses Absen --> P[Tampilkan Pesan Sukses, Buzzer OK]
    O -- Sudah Absen --> Q[Tampilkan "Sudah Absen", Buzzer Warning]
    O -- Tidak Terdaftar --> R[Tampilkan "Tidak Terdaftar", Buzzer Gagal]
    
    %% Kembali ke awal
    I --> C
    J --> C
    M --> C
    P --> C
    Q --> C
    R --> C
```

---

## 3. Teknologi Kunci

Berikut adalah alat-alat utama yang membuat sistem ini berjalan:

-   **Laravel Framework**: Digunakan sebagai backend karena sangat aman dan cepat dalam mengolah database.
-   **ESP32 Microcontroller**: Chip canggih yang sudah punya fitur WiFi bawaan untuk menghubungkan alat fisik ke internet.
-   **RFID MFRC522**: Sensor yang digunakan untuk membaca kartu identitas tanpa sentuh.
-   **MySQL**: Database untuk menyimpan ribuan data siswa dan riwayat absensi secara permanen.
-   **REST API**: Jembatan komunikasi "bahasa" yang digunakan agar ESP32 dan Laravel bisa saling ngobrol melalui internet menggunakan format data JSON.
-   **Arduino IDE (C++)**: Bahasa pemrograman yang digunakan untuk menulis perintah di dalam chip ESP32.

---

### Tips Presentasi:
*Fokuslah pada bagaimana alat ini menyelesaikan masalah (otomatisasi absensi) dan bagaimana integrasi antara hardware dan software membuat data menjadi real-time.*

Selamat berjuang dengan presentasinya! 🚀
