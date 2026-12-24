fn main() {
    let target = std::env::var("TARGET").unwrap_or_default();
    if target.contains("apple-ios") {
        cc::Build::new()
            .file("native/scene.m")
            .flag("-fobjc-arc")
            .compile("studworks_ios_scene");
        println!("cargo:rustc-link-lib=framework=UIKit");
        println!("cargo:rustc-link-lib=framework=Foundation");
        println!("cargo:rustc-link-arg=-ObjC");
        println!("cargo:rerun-if-changed=native/scene.m");
    }
}
